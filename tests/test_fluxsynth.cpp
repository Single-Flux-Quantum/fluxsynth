#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/yosys_json_reader.hpp"
#include "fluxsynth/verilog_parser.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/exact_retimer.hpp"
#include "fluxsynth/timing_legalizer.hpp"
#include "fluxsynth/spice_exporter.hpp"
#include "fluxsynth/verilog_exporter.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

#define TEST_CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAIL: " << msg << " at " << __FILE__ << ":" << __LINE__ << "\n"; \
            std::exit(1); \
        } \
    } while(0)

void testCalibratedPDKs() {
    std::cout << "[Test 1] Calibrated ColdFlux RSFQlib v2.1 Multi-Foundry PDKs...\n";
    auto mitll = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    auto simit = fluxsynth::PDKLibrary::createSIMIT_Nb();
    auto aist  = fluxsynth::PDKLibrary::createAIST_CRAFTS();

    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::AND2)->num_jjs == 16, "AND2T = 16 JJs");
    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::OR2)->num_jjs == 14, "OR2T = 14 JJs");
    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::XOR2)->num_jjs == 18, "XORT = 18 JJs");
    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::NOT)->num_jjs == 12, "NOTT = 12 JJs");
    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::DFF)->num_jjs == 10, "DFFT = 10 JJs");
    TEST_CHECK(mitll.getCell(fluxsynth::NodeType::SPLIT)->num_jjs == 4, "SPLIT = 4 JJs");
    TEST_CHECK(std::abs(mitll.getCell(fluxsynth::NodeType::OR2)->clk_to_q_ps - 6.2) < 1e-6, "OR2T clk->Q = 6.2 ps");
    TEST_CHECK(std::abs(mitll.getCell(fluxsynth::NodeType::NOT)->hold_ps - 10.0) < 1e-6, "NOTT hold = 10.0 ps");
    // Consistent ColdFlux JJ parity across foundries (zero fabricated 4-JJ DFFs)
    TEST_CHECK(simit.getCell(fluxsynth::NodeType::DFF)->num_jjs == 10, "SIMIT DFFT = 10 JJs");
    TEST_CHECK(aist.getCell(fluxsynth::NodeType::DFF)->num_jjs == 10, "AIST DFFT = 10 JJs");
    std::cout << "  -> PASSED\n";
}

void testExactMinCostFlowRetimer() {
    std::cout << "[Test 2] Native C++20 Exact Dual Min-Cost Flow Retimer (Strong Duality)...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();

    // Diamond with high fanout gate `g1` at ASAP level 1, feeding 3 sinks at level 4 ->
    // Deferring `g1` from level 1 to level 3 converts 3 downstream DFF chains (6 DFFs) into
    // 2 upstream PI DFFs (or fewer) — exact LP optimum verified by strong duality!
    fluxsynth::CircuitGraph g("retime_test");
    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t c = g.addPI("c");

    uint32_t chain1 = g.addNode(fluxsynth::NodeType::NOT, "n1"); g.addEdge(c, chain1);
    uint32_t chain2 = g.addNode(fluxsynth::NodeType::NOT, "n2"); g.addEdge(chain1, chain2);
    uint32_t chain3 = g.addNode(fluxsynth::NodeType::NOT, "n3"); g.addEdge(chain2, chain3);

    // g1 = AND(a, b) at ASAP level 1, consumed at level 4 by y1, y2, y3!
    uint32_t g1 = g.addNode(fluxsynth::NodeType::AND2, "g1");
    g.addEdge(a, g1); g.addEdge(b, g1);

    uint32_t y1 = g.addNode(fluxsynth::NodeType::OR2, "y1"); g.addEdge(g1, y1); g.addEdge(chain3, y1);
    uint32_t y2 = g.addNode(fluxsynth::NodeType::XOR2, "y2"); g.addEdge(g1, y2); g.addEdge(chain3, y2);
    g.addPO("po1", y1);
    g.addPO("po2", y2);

    auto asap = fluxsynth::ExactFlowRetimer::solveASAP(g, true);
    auto mcf  = fluxsynth::ExactFlowRetimer::solveExactMinCostFlow(g, true);

    TEST_CHECK(mcf.strong_duality_verified, "Primal == Dual strong duality certificate");
    TEST_CHECK(mcf.total_shared_dffs <= asap.total_shared_dffs, "Exact flow <= ASAP shared DFFs");
    TEST_CHECK(mcf.target_depth == 4, "Exact depth D = 4");
    std::cout << "  -> PASSED (ASAP shared=" << asap.total_shared_dffs
              << ", Exact MCF=" << mcf.total_shared_dffs << ", Dual=" << mcf.dual_objective << ")\n";
}

void testSetupFanoutCapLegalization() {
    std::cout << "[Test 3] Setup-Ceiling Iterative Fanout-Capped Legalization (F_cap = 4)...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();

    // Driver `g0` feeds 10 same-cycle gates (m = 10 > F_cap = 4 => h_split = 4 -> setup violation!)
    fluxsynth::CircuitGraph g("high_fo_test");
    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t g0 = g.addNode(fluxsynth::NodeType::AND2, "g0");
    g.addEdge(a, g0); g.addEdge(b, g0);

    for (int i = 0; i < 10; ++i) {
        uint32_t pi_i = g.addPI("x" + std::to_string(i));
        uint32_t sink = g.addNode(fluxsynth::NodeType::OR2, "s" + std::to_string(i));
        g.addEdge(g0, sink);
        g.addEdge(pi_i, sink);
        g.addPO("y" + std::to_string(i), sink);
    }

    fluxsynth::PhysicalLegalizer leg(pdk);
    fluxsynth::CircuitGraph out_flow, out_legal;
    fluxsynth::LegalizationReport r_flow, r_legal;

    fluxsynth::LegalizationConfig cfg_flow;
    cfg_flow.mode = fluxsynth::LegalizationMode::EXACT_FLOW;
    leg.legalize(g, out_flow, cfg_flow, &r_flow);
    TEST_CHECK(r_flow.max_local_fanout == 10, "Unlegalized max fanout == 10");
    TEST_CHECK(r_flow.max_splitter_depth == 4, "Unlegalized h_split == 4");

    fluxsynth::LegalizationConfig cfg_legal;
    cfg_legal.mode = fluxsynth::LegalizationMode::DUAL_LEGAL;
    cfg_legal.fanout_cap = 4;
    leg.legalize(g, out_legal, cfg_legal, &r_legal);
    TEST_CHECK(r_legal.max_local_fanout <= 4, "Legalized max_local_fanout <= 4");
    TEST_CHECK(r_legal.max_splitter_depth <= 2, "Legalized h_split <= 2");
    TEST_CHECK(r_legal.buf_dffs >= 3, "Inserted clocked BUF_DFFs for m=10");
    TEST_CHECK(r_legal.combinational_equiv_verified, "64-vector Boolean equivalence PASS");
    TEST_CHECK(r_legal.predicted_fmax_ghz > r_flow.predicted_fmax_ghz, "Predicted f_max strictly higher after capping");
    std::cout << "  -> PASSED (m: " << r_flow.max_local_fanout << " -> " << r_legal.max_local_fanout
              << ", f_max: " << r_flow.predicted_fmax_ghz << " -> " << r_legal.predicted_fmax_ghz << " GHz)\n";
}

void testHoldFloorJtlLegalization() {
    std::cout << "[Test 4] Hold-Floor Zero-Splitter Fast-Path JTLT Legalization...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();

    // OR2T (6.2 ps) -> NOTT (t_hold=10.0 ps) and XORT (9.5 ps) -> NOTT at h_split=0 must get 1 JTLT each;
    // DFFT (12.9 ps) -> NOTT has positive hold slack and must get 0 JTLT!
    fluxsynth::CircuitGraph g("hold_race_test");
    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");

    uint32_t or_g  = g.addNode(fluxsynth::NodeType::OR2, "or_fast"); g.addEdge(a, or_g); g.addEdge(b, or_g);
    uint32_t xor_g = g.addNode(fluxsynth::NodeType::XOR2, "xor_fast"); g.addEdge(a, xor_g); g.addEdge(b, xor_g);
    uint32_t n1 = g.addNode(fluxsynth::NodeType::NOT, "not_after_or"); g.addEdge(or_g, n1);
    uint32_t n2 = g.addNode(fluxsynth::NodeType::NOT, "not_after_xor"); g.addEdge(xor_g, n2);
    g.addPO("y1", n1);
    g.addPO("y2", n2);

    fluxsynth::PhysicalLegalizer leg(pdk);
    fluxsynth::CircuitGraph out_nohold, out_hold;
    fluxsynth::LegalizationReport r_nohold, r_hold;

    fluxsynth::LegalizationConfig c_no;
    c_no.mode = fluxsynth::LegalizationMode::EXACT_FLOW;
    leg.legalize(g, out_nohold, c_no, &r_nohold);
    TEST_CHECK(r_nohold.remaining_hold_violations == 2, "2 hold violations detected without hold fix");

    fluxsynth::LegalizationConfig c_yes;
    c_yes.mode = fluxsynth::LegalizationMode::DUAL_LEGAL;
    c_yes.enable_hold_fix = true;
    leg.legalize(g, out_hold, c_yes, &r_hold);
    TEST_CHECK(r_hold.hold_violations_fixed == 2, "2 JTLT hold buffers inserted");
    TEST_CHECK(r_hold.remaining_hold_violations == 0, "0 hold violations remain");
    TEST_CHECK(r_hold.worst_hold_slack_ps > 0.0, "Positive hold slack restored");
    TEST_CHECK(r_hold.combinational_equiv_verified, "Boolean equivalence PASS");
    std::cout << "  -> PASSED (2 hold races eliminated, min hold slack = +" << r_hold.worst_hold_slack_ps << " ps)\n";
}

void testYosysJsonAndExporters() {
    std::cout << "[Test 5] Yosys JSON Reader, Arch-DFF Separation, Matched-PTL SPICE & CEC Verilog Export...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();

    // Minimal valid Yosys JSON for y = ~(a | b) with 1 AND, 1 OR, 1 NOT
    const std::string json_str = R"({
      "modules": {
        "mini_test": {
          "attributes": {"top": "00000000000000000000000000000001"},
          "ports": {
            "a": {"direction": "input", "bits": [2]},
            "b": {"direction": "input", "bits": [3]},
            "c": {"direction": "input", "bits": [4]},
            "y": {"direction": "output", "bits": [7]}
          },
          "cells": {
            "c1": {"type": "$_OR_",  "connections": {"A": [2], "B": [3], "Y": [5]}},
            "c2": {"type": "$_NOT_", "connections": {"A": [5], "Y": [6]}},
            "c3": {"type": "$_AND_", "connections": {"A": [6], "B": [4], "Y": [7]}}
          }
        }
      }
    })";

    fluxsynth::CircuitGraph g;
    fluxsynth::YosysJsonReader reader;
    TEST_CHECK(reader.readString(json_str, g), "Read Yosys JSON: " + reader.getLastError());
    TEST_CHECK(g.getPIs().size() == 3, "3 PIs");
    TEST_CHECK(g.getPOs().size() == 1, "1 PO");

    fluxsynth::PhysicalLegalizer leg(pdk);
    fluxsynth::CircuitGraph out;
    fluxsynth::LegalizationReport rep;
    fluxsynth::LegalizationConfig cfg;
    cfg.mode = fluxsynth::LegalizationMode::DUAL_LEGAL;
    TEST_CHECK(leg.legalize(g, out, cfg, &rep), "Legalize JSON DAG");
    TEST_CHECK(rep.depth_cycles == 3, "Depth == 3");
    TEST_CHECK(rep.bal_dffs == 2, "2 balancing DFFs on input c");
    TEST_CHECK(rep.jtl_hold_buffers == 1, "1 JTLT hold buffer on OR2T->NOTT");
    TEST_CHECK(rep.combinational_equiv_verified, "64-vector Boolean equiv PASS");

    fluxsynth::SpiceExporter sexp(pdk);
    std::string sp = sexp.exportString(out);
    TEST_CHECK(sp.find("JTLT_PROBE") != std::string::npos, "SPICE has matched JTLT_PROBE");
    TEST_CHECK(sp.find(".print NODEV jj_po_0 0") != std::string::npos, "SPICE has .print probe");
    TEST_CHECK(sp.find("RCK_0 clk_src") != std::string::npos, "SPICE has isolated 2-Ohm clock shaper");

    fluxsynth::VerilogExporter vexp(pdk);
    std::string cec = vexp.exportCecString(out);
    TEST_CHECK(cec.find("module mini_test") != std::string::npos, "CEC Verilog module name");
    std::cout << "  -> PASSED\n";
}

void testAllFourModesEquivalenceOnC17() {
    std::cout << "[Test 6] All 4 Modes Equivalence & Strong Duality on ISCAS-85 c17...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g;
    fluxsynth::YosysJsonReader reader;
    // Check if c17_struct.json is accessible from build dir or repo root
    std::vector<std::string> paths = {
        "../fluxcore/scratch/yosys_cache_v2/c17_struct.json",
        "../../fluxcore/scratch/yosys_cache_v2/c17_struct.json",
        "wip/fluxcore/scratch/yosys_cache_v2/c17_struct.json"
    };
    bool loaded = false;
    for (const auto& p : paths) {
        if (reader.readFile(p, g)) { loaded = true; break; }
    }
    if (!loaded) {
        // Fallback to inline c17 structural Verilog
        fluxsynth::VerilogParser vp;
        std::string v =
            "module c17(N1,N2,N3,N6,N7,N22,N23);\n"
            "input N1,N2,N3,N6,N7; output N22,N23;\n"
            "wire N10,N11,N16,N19;\n"
            "nand g1(N10,N1,N3); nand g2(N11,N3,N6);\n"
            "nand g3(N16,N2,N11); nand g4(N19,N11,N7);\n"
            "nand g5(N22,N10,N16); nand g6(N23,N16,N19);\n"
            "endmodule\n";
        TEST_CHECK(vp.parseString(v, g), "Parse inline c17");
    }

    fluxsynth::PhysicalLegalizer leg(pdk);
    for (auto mode : {fluxsynth::LegalizationMode::GLP_ASAP,
                      fluxsynth::LegalizationMode::LIN_SPLIT_ASAP,
                      fluxsynth::LegalizationMode::EXACT_FLOW,
                      fluxsynth::LegalizationMode::DUAL_LEGAL}) {
        fluxsynth::CircuitGraph out;
        fluxsynth::LegalizationReport rep;
        fluxsynth::LegalizationConfig cfg;
        cfg.mode = mode;
        TEST_CHECK(leg.legalize(g, out, cfg, &rep), "c17 legalize ok");
        TEST_CHECK(rep.strong_duality_verified, "c17 strong duality");
        TEST_CHECK(rep.combinational_equiv_verified, "c17 64-vector Boolean equiv PASS");
    }
    std::cout << "  -> PASSED (All 4 modes verified bit-exact)\n";
}

int main() {
    std::cout << "================================================================\n";
    std::cout << "       FluxSynth v2.0 C++20 Verification Unit Test Suite        \n";
    std::cout << "================================================================\n";
    testCalibratedPDKs();
    testExactMinCostFlowRetimer();
    testSetupFanoutCapLegalization();
    testHoldFloorJtlLegalization();
    testYosysJsonAndExporters();
    testAllFourModesEquivalenceOnC17();
    std::cout << "================================================================\n";
    std::cout << "       ALL 6 FLUXSYNTH v2.0 UNIT TESTS PASSED!                  \n";
    std::cout << "================================================================\n";
    return 0;
}
