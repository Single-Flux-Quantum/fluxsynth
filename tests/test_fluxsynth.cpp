#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/verilog_parser.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/tech_mapper.hpp"
#include "fluxsynth/splitter_synthesizer.hpp"
#include "fluxsynth/path_balancer.hpp"
#include "fluxsynth/spice_exporter.hpp"
#include "fluxsynth/verilog_exporter.hpp"

#include <iostream>
#include <cstdlib>

#define TEST_CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "FAIL: " << msg << " at " << __FILE__ << ":" << __LINE__ << "\n"; \
            std::exit(1); \
        } \
    } while(0)

void testPDK() {
    std::cout << "[Test 1] Testing Multi-PDK Libraries...\n";
    auto mitll = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    TEST_CHECK(mitll.getName() == "mitll_sfq5ee", "MIT-LL name check");
    TEST_CHECK(mitll.getRowHeight() == 70.0, "MIT-LL row height");
    const auto* and2 = mitll.getCell(fluxsynth::NodeType::AND2);
    TEST_CHECK(and2 != nullptr, "MIT-LL AND2 exists");
    TEST_CHECK(and2->name == "AND2T", "AND2T name");
    TEST_CHECK(and2->num_jjs == 6, "AND2T JJ count");

    auto aist = fluxsynth::PDKLibrary::createAIST_CRAFTS();
    TEST_CHECK(aist.getName() == "aist_crafts", "AIST name check");
    TEST_CHECK(aist.getRowHeight() == 60.0, "AIST row height");

    auto simit = fluxsynth::PDKLibrary::createSIMIT_Nb();
    TEST_CHECK(simit.getName() == "simit_nb", "SIMIT name check");
    std::cout << "  -> PASSED\n";
}

void testCircuitGraph() {
    std::cout << "[Test 2] Testing CircuitGraph and CSR Export...\n";
    fluxsynth::CircuitGraph g("test_graph");
    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t g1 = g.addNode(fluxsynth::NodeType::AND2, "and_gate");
    g.addEdge(a, g1);
    g.addEdge(b, g1);
    uint32_t y = g.addPO("y", g1);

    std::vector<uint32_t> sorted;
    TEST_CHECK(g.topologicalSort(sorted), "topological sort");
    TEST_CHECK(sorted.size() == 4, "sorted size");

    g.computeLevels();
    TEST_CHECK(g.getNode(a).level == 0, "PI level");
    TEST_CHECK(g.getNode(b).level == 0, "PI level");
    TEST_CHECK(g.getNode(g1).level == 1, "gate level");
    TEST_CHECK(g.getNode(y).level == 1, "PO level");

    auto csr = g.exportCSR();
    TEST_CHECK(csr.node_types.size() == 4, "CSR node size");
    TEST_CHECK(csr.fanin_offsets.size() == 5, "CSR fanin offsets");
    std::cout << "  -> PASSED\n";
}

void testFanoutSplitterSynthesis() {
    std::cout << "[Test 3] Testing Superconducting Fan-out = 1 Splitter Trees...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("fanout_test");
    uint32_t src = g.addPI("clk_in");
    uint32_t d1 = g.addNode(fluxsynth::NodeType::DFF, "d1");
    uint32_t d2 = g.addNode(fluxsynth::NodeType::DFF, "d2");
    uint32_t d3 = g.addNode(fluxsynth::NodeType::DFF, "d3");
    uint32_t d4 = g.addNode(fluxsynth::NodeType::DFF, "d4");

    g.addEdge(src, d1);
    g.addEdge(src, d2);
    g.addEdge(src, d3);
    g.addEdge(src, d4);
    TEST_CHECK(g.getNode(src).fanout.size() == 4, "initial fanout");

    fluxsynth::SplitterSynthesizer synth(pdk);
    synth.synthesize(g);

    // Source node should now drive only 1 root splitter (Fanout = 1 rule enforced!)
    TEST_CHECK(g.getNode(src).fanout.size() == 1, "post-synth fanout = 1");

    // Max fanout in entire graph should now be <= 2
    auto stats = g.computeStats();
    TEST_CHECK(stats.max_fanout <= 2, "binary tree fanout bound");
    TEST_CHECK(stats.num_splitters == 3, "3 splitters synthesized for 4 branches");
    std::cout << "  -> PASSED (3 splitters synthesized for 4 branches)\n";
}

void testPathBalancer() {
    std::cout << "[Test 4] Testing Gate-Level Pipelining (GLP) Path Balancer...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("glp_test");

    // Path 1: in1 -> and1 -> and2 (level 2)
    // Path 2: in2 --------> and2 (unbalanced! arrives 1 cycle early at level 0)
    uint32_t in1 = g.addPI("in1");
    uint32_t in2 = g.addPI("in2");
    uint32_t dummy = g.addPI("dummy");

    uint32_t and1 = g.addNode(fluxsynth::NodeType::AND2, "and1");
    g.addEdge(in1, and1);
    g.addEdge(dummy, and1);

    uint32_t and2 = g.addNode(fluxsynth::NodeType::AND2, "and2");
    g.addEdge(and1, and2);
    g.addEdge(in2, and2);

    fluxsynth::PathBalancer balancer(pdk);
    fluxsynth::BalancerStats stats;
    balancer.balance(g, &stats);

    TEST_CHECK(stats.dffs_inserted == 1, "1 DFF inserted for slack balancing");
    TEST_CHECK(stats.balanced_paths == 1, "1 path balanced");

    const auto& and2_node = g.getNode(and2);
    TEST_CHECK(and2_node.fanin.size() == 2, "and2 fanin size");
    uint32_t in_a = and2_node.fanin[0];
    uint32_t in_b = and2_node.fanin[1];
    TEST_CHECK(g.getNode(in_a).level == g.getNode(in_b).level, "converging input levels equalized");
    std::cout << "  -> PASSED (1 synchronization DFF inserted, levels equalized)\n";
}

void testVerilogParser() {
    std::cout << "[Test 5] Testing Verilog Parser on Boolean logic...\n";
    std::string verilog_code = R"(
        module simple_alu (
            input wire a,
            input wire b,
            input wire cin,
            output wire sum,
            output wire cout
        );
            assign sum = a ^ b ^ cin;
            assign cout = (a & b) | (cin & (a ^ b));
        endmodule
    )";

    fluxsynth::CircuitGraph g;
    fluxsynth::VerilogParser parser;
    bool ok = parser.parseString(verilog_code, g);
    TEST_CHECK(ok, "parseString failed: " + parser.getLastError());

    auto stats = g.computeStats();
    TEST_CHECK(stats.num_pis == 3, "PI count is 3 (a, b, cin)");
    TEST_CHECK(stats.num_pos == 2, "PO count is 2 (sum, cout)");
    TEST_CHECK(stats.num_gates > 0, "gates parsed");
    std::cout << "  -> PASSED (Parsed " << stats.num_pis << " inputs, " << stats.num_pos << " outputs, " << stats.num_gates << " gates)\n";
}

void testEndToEndSynthesis() {
    std::cout << "[Test 6] End-to-End Synthesis on Brent-Kung Adder (projects/core)...\n";
    std::string adder_path = "D:/proj/designs/sfq-lab/projects/core/libraries/adders/configurable_brent_kung_adder.v";

    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g;
    fluxsynth::VerilogParser parser;
    fluxsynth::ParserOptions opts;
    opts.parameters["DATA_WIDTH"] = 4; // 4-bit Brent-Kung adder

    bool parse_ok = parser.parseFile(adder_path, g, opts);
    TEST_CHECK(parse_ok, "parseFile failed: " + parser.getLastError());

    // 1. Tech mapping
    fluxsynth::TechMapper mapper(pdk);
    mapper.map(g);

    // 2. Fanout splitters
    fluxsynth::SplitterSynthesizer splitter(pdk);
    splitter.synthesize(g);

    // 3. Path balancing
    fluxsynth::PathBalancer balancer(pdk);
    fluxsynth::BalancerStats bstats;
    balancer.balance(g, &bstats);

    auto stats = g.computeStats();
    TEST_CHECK(stats.num_pis > 0, "Brent-Kung has PIs");
    TEST_CHECK(stats.num_pos > 0, "Brent-Kung has POs");
    TEST_CHECK(stats.num_gates > 0, "Brent-Kung has gates");
    TEST_CHECK(stats.max_fanout <= 2, "Splitter tree limits max fanout <= 2");

    // 4. Exporters
    fluxsynth::SpiceExporter s_exp(pdk);
    std::string spice_netlist = s_exp.exportString(g);
    TEST_CHECK(!spice_netlist.empty(), "SPICE netlist non-empty");

    fluxsynth::VerilogExporter v_exp(pdk);
    std::string v_netlist = v_exp.exportString(g);
    TEST_CHECK(!v_netlist.empty(), "Verilog netlist non-empty");

    std::cout << "  -> PASSED: 4-bit Brent-Kung Adder Synthesized for MIT-LL SFQ5ee!\n";
    std::cout << "     * PIs: " << stats.num_pis << " | POs: " << stats.num_pos << "\n";
    std::cout << "     * Logic Gates: " << stats.num_gates << " | Active Splitters: " << stats.num_splitters << " | Balancing DFFs: " << stats.num_dffs << "\n";
    std::cout << "     * Total JJs: " << stats.total_jjs << " | GLP Depth: " << stats.logic_depth << " cycles\n";
}

int main() {
    std::cout << "=======================================================\n";
    std::cout << "   Running FluxSynth High-Performance Test Suite       \n";
    std::cout << "=======================================================\n";

    testPDK();
    testCircuitGraph();
    testFanoutSplitterSynthesis();
    testPathBalancer();
    testVerilogParser();
    testEndToEndSynthesis();

    std::cout << "=======================================================\n";
    std::cout << "   ALL 6 TESTS PASSED SUCCESSFULLY!                    \n";
    std::cout << "=======================================================\n";
    return 0;
}
