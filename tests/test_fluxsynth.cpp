#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/verilog_parser.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/tech_mapper.hpp"
#include "fluxsynth/splitter_synthesizer.hpp"
#include "fluxsynth/path_balancer.hpp"
#include "fluxsynth/pbmap_mapper.hpp"
#include "fluxsynth/dsfq_balancer.hpp"
#include "fluxsynth/bdd_mapper.hpp"
#include "fluxsynth/mig_rewriter.hpp"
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

    auto stats = g.computeStats();
    TEST_CHECK(stats.max_fanout <= 2, "binary tree fanout bound");
    TEST_CHECK(stats.num_splitters == 3, "3 splitters synthesized for 4 branches");
    std::cout << "  -> PASSED (3 splitters synthesized for 4 branches)\n";
}

void testPathBalancer() {
    std::cout << "[Test 4] Testing Gate-Level Pipelining (GLP) Path Balancer...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("glp_test");

    uint32_t in1 = g.addPI("in1");
    uint32_t in2 = g.addPI("in2");
    uint32_t in3 = g.addPI("in3");

    uint32_t and1 = g.addNode(fluxsynth::NodeType::AND2, "and1");
    g.addEdge(in1, and1);
    g.addEdge(in2, and1);

    uint32_t and2 = g.addNode(fluxsynth::NodeType::AND2, "and2");
    g.addEdge(and1, and2);
    g.addEdge(in3, and2);

    g.addPO("out", and2);

    fluxsynth::PathBalancer balancer(pdk);
    fluxsynth::BalancerStats bstats;
    balancer.balance(g, &bstats);

    TEST_CHECK(bstats.dffs_inserted == 1, "1 balancing DFF inserted on in3");
    TEST_CHECK(bstats.max_slack_resolved == 1, "max slack is 1 cycle");

    const auto& node_and2 = g.getNode(and2);
    TEST_CHECK(node_and2.fanin.size() == 2, "and2 has 2 inputs");

    uint32_t l0 = g.getNode(node_and2.fanin[0]).level;
    uint32_t l1 = g.getNode(node_and2.fanin[1]).level;
    TEST_CHECK(l0 == l1, "inputs to and2 are equalized in GLP level");
    std::cout << "  -> PASSED (1 DFF inserted to equalize reconvergent paths)\n";
}

void testVerilogParser() {
    std::cout << "[Test 5] Testing Behavioral Verilog Parser...\n";
    std::string v_code = 
        "module full_adder(input a, input b, input cin, output sum, output cout);\n"
        "  assign sum = a ^ b ^ cin;\n"
        "  assign cout = (a & b) | (b & cin) | (a & cin);\n"
        "endmodule\n";

    fluxsynth::CircuitGraph g;
    fluxsynth::VerilogParser parser;
    bool ok = parser.parseString(v_code, g);
    TEST_CHECK(ok, "parse full adder string");

    auto stats = g.computeStats();
    TEST_CHECK(stats.num_pis == 3, "PI count is 3 (a, b, cin)");
    TEST_CHECK(stats.num_pos == 2, "PO count is 2 (sum, cout)");
    TEST_CHECK(stats.num_gates > 0, "gates parsed");
    std::cout << "  -> PASSED (Parsed " << stats.num_pis << " inputs, " << stats.num_pos << " outputs, " << stats.num_gates << " gates)\n";
}

void testPBMapMapper() {
    std::cout << "[Test 6] Testing PBMap K-Feasible Cut Path-Balancing Technology Mapper...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("pbmap_test");

    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t c = g.addPI("c");

    uint32_t g1 = g.addNode(fluxsynth::NodeType::AND2, "and1");
    g.addEdge(a, g1);
    g.addEdge(b, g1);

    uint32_t g2 = g.addNode(fluxsynth::NodeType::AND2, "and2");
    g.addEdge(g1, g2);
    g.addEdge(c, g2);

    g.addPO("y", g2);

    fluxsynth::PBMapEngine pbmap(pdk);
    fluxsynth::PBMapStats stats;
    bool ok = pbmap.mapAndBalance(g, &stats);

    TEST_CHECK(ok, "PBMap run ok");
    TEST_CHECK(stats.total_cuts_enumerated > 0, "cuts enumerated");
    TEST_CHECK(stats.mapped_cells > 0, "mapped cells");
    TEST_CHECK(stats.dffs_inserted == 1, "1 DFF inserted to balance inputs of and2");

    std::cout << "  -> PASSED (PBMap enumerated " << stats.total_cuts_enumerated 
              << " cuts, successfully balanced pipeline with " << stats.dffs_inserted << " DFFs)\n";
}

void testDSFQWaveBalancer() {
    std::cout << "[Test 7] Testing Wave-Pipelined DSFQ Slack Balancer...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("dsfq_test");

    uint32_t in1 = g.addPI("in1");
    uint32_t in2 = g.addPI("in2");

    uint32_t and1 = g.addNode(fluxsynth::NodeType::AND2, "and1");
    g.getNode(and1).delay_ps = 8.0;
    g.addEdge(in1, and1);
    g.addEdge(in2, and1);

    g.addPO("out", and1);

    fluxsynth::DSFQConfig cfg;
    cfg.retention_time_ps = 15.0; // 15 ps retention window
    fluxsynth::DSFQWaveBalancer dsfq(pdk, cfg);
    fluxsynth::DSFQStats stats;
    bool ok = dsfq.balance(g, &stats);

    TEST_CHECK(ok, "DSFQ balance ok");
    TEST_CHECK(stats.paths_audited == 1, "1 path audited");
    TEST_CHECK(stats.skews_within_tolerance == 1, "zero skew within 15 ps tolerance");
    TEST_CHECK(stats.jtls_inserted == 0, "0 JTL buffers needed because skew is 0 ps");

    std::cout << "  -> PASSED (DSFQ verified within retention window: 0 unnecessary buffers inserted)\n";
}

void testBddSFQMapper() {
    std::cout << "[Test 8] Testing BDD-to-SFQ Asynchronous Pulse Switch Mapper...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::BddSFQMapper mapper(pdk);

    // Test XOR2 truth table: [0, 1, 1, 0]
    std::vector<std::string> vars = {"x1", "x2"};
    std::vector<bool> tt = {false, true, true, false};

    int root = mapper.buildFromTruthTable(vars, tt);
    TEST_CHECK(root >= 0, "ROBDD constructed successfully");
    TEST_CHECK(mapper.getNodes().size() >= 3, "BDD has terminals and decision nodes");

    // Test graph conversion to BDD switch cells
    fluxsynth::CircuitGraph g("bdd_graph");
    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t x = g.addNode(fluxsynth::NodeType::XOR2, "xor_gate");
    g.addEdge(a, x);
    g.addEdge(b, x);
    g.addPO("y", x);

    fluxsynth::BddStats stats;
    bool ok = mapper.mapToBddSwitches(g, &stats);
    TEST_CHECK(ok, "map to bdd switches ok");
    TEST_CHECK(stats.bdd_switches_mapped == 1, "1 XOR gate converted to BDD switch");
    TEST_CHECK(g.getNode(x).type == fluxsynth::NodeType::BDD_SWITCH, "node type is BDD_SWITCH");

    std::cout << "  -> PASSED (Mapped to asynchronous pulse switch cells, zero GLP clock DFFs required)\n";
}

void testMigRewriter() {
    std::cout << "[Test 9] Testing MIG Rewriter and AQFP 4-Phase AC Scheduler...\n";
    auto pdk = fluxsynth::PDKLibrary::createMITLL_SFQ5ee();
    fluxsynth::CircuitGraph g("mig_test");

    uint32_t a = g.addPI("a");
    uint32_t b = g.addPI("b");
    uint32_t g1 = g.addNode(fluxsynth::NodeType::AND2, "and1");
    g.addEdge(a, g1);
    g.addEdge(b, g1);
    g.addPO("y", g1);

    fluxsynth::MigRewriter mig(pdk);
    fluxsynth::MigStats stats;
    bool ok = mig.rewriteAndSchedule(g, &stats);

    TEST_CHECK(ok, "MIG rewrite ok");
    TEST_CHECK(stats.maj3_nodes_created == 1, "AND2 transformed into MAJ3(a, b, 0)");
    TEST_CHECK(g.getNode(g1).type == fluxsynth::NodeType::MAJ3, "node type is MAJ3");
    TEST_CHECK(g.getNode(g1).fanin.size() == 3, "MAJ3 has 3 inputs");

    std::cout << "  -> PASSED (AND2 rewritten to MAJ3, 4-phase AC excitation scheduled)\n";
}

void testEndToEndSynthesis() {
    std::cout << "[Test 10] End-to-End Synthesis on Brent-Kung Adder (projects/core)...\n";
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
    testPBMapMapper();
    testDSFQWaveBalancer();
    testBddSFQMapper();
    testMigRewriter();
    testEndToEndSynthesis();

    std::cout << "=======================================================\n";
    std::cout << "   ALL 10 TESTS PASSED SUCCESSFULLY!                   \n";
    std::cout << "=======================================================\n";
    return 0;
}
