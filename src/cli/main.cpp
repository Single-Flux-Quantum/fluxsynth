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
#include <string>
#include <iomanip>

void printUsage() {
    std::cout << "FluxSynth: High-Performance Superconducting Logic Synthesis Engine (C++20)\n\n"
              << "Usage: fluxsynth-cli -i <input.v> -o <output_file> [options]\n\n"
              << "Options:\n"
              << "  -i, --input <file>     Input Verilog file (.v)\n"
              << "  -o, --output <file>    Output file (.cir or .v)\n"
              << "  --algo <name>          Synthesis Algorithm:\n"
              << "                           pbmap     - USC PBMap Cut-Balancing Technology Mapping\n"
              << "                           coldfux   - ColdFlux / SFQmap GLP Synchronous Flow (default)\n"
              << "                           bdd       - Yokohama Asynchronous ROBDD Switch Flow\n"
              << "                           dsfq      - Wave-Pipelined Dynamic SFQ Slack Flow\n"
              << "                           mig       - EPFL Majority-Inverter & 4-Phase AC AQFP\n"
              << "  --pdk <name>           Target PDK: mitll_sfq5ee (default), aist_crafts, simit_nb\n"
              << "  --retention <ps>       DSFQ gate input retention time (default: 15.0 ps)\n"
              << "  -w, --width <val>      Set parameter DATA_WIDTH (default: 8)\n"
              << "  --stats                Print detailed circuit and pipeline statistics\n"
              << "  -h, --help             Display this help message\n";
}

int main(int argc, char** argv) {
    std::string input_path;
    std::string output_path;
    std::string pdk_name = "mitll_sfq5ee";
    std::string algo = "coldfux";
    double retention_ps = 15.0;
    int data_width = 8;
    bool print_stats = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-i" || arg == "--input") && i + 1 < argc) {
            input_path = argv[++i];
        } else if ((arg == "-o" || arg == "--output") && i + 1 < argc) {
            output_path = argv[++i];
        } else if (arg == "--pdk" && i + 1 < argc) {
            pdk_name = argv[++i];
        } else if (arg == "--algo" && i + 1 < argc) {
            algo = argv[++i];
        } else if (arg == "--retention" && i + 1 < argc) {
            retention_ps = std::stod(argv[++i]);
        } else if ((arg == "-w" || arg == "--width") && i + 1 < argc) {
            data_width = std::stoi(argv[++i]);
        } else if (arg == "--stats") {
            print_stats = true;
        } else if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        }
    }

    if (input_path.empty()) {
        std::cerr << "Error: No input Verilog file specified. Run with -h for help.\n";
        return 1;
    }

    if (output_path.empty()) {
        output_path = input_path + ".cir";
    }

    // 1. Select target PDK
    fluxsynth::PDKType pdk_type = fluxsynth::PDKType::MITLL_SFQ5EE;
    if (pdk_name == "aist_crafts") {
        pdk_type = fluxsynth::PDKType::AIST_CRAFTS;
    } else if (pdk_name == "simit_nb") {
        pdk_type = fluxsynth::PDKType::SIMIT_NB;
    }
    fluxsynth::PDKLibrary pdk(pdk_type);

    std::cout << "[FluxSynth] Starting Superconducting Logic Synthesis Engine...\n";
    std::cout << "  -> Input:        " << input_path << "\n";
    std::cout << "  -> Target PDK:   " << pdk.getName() << "\n";
    std::cout << "  -> Algorithm:    " << algo << "\n";
    std::cout << "  -> DATA_WIDTH:   " << data_width << "\n";

    // 2. Parse Verilog RTL
    fluxsynth::CircuitGraph graph;
    fluxsynth::VerilogParser parser;
    fluxsynth::ParserOptions parse_opts;
    parse_opts.parameters["DATA_WIDTH"] = data_width;

    if (!parser.parseFile(input_path, graph, parse_opts)) {
        std::cerr << "Error parsing Verilog: " << parser.getLastError() << "\n";
        return 1;
    }
    std::cout << "  [1/4] Verilog parsed successfully. Raw nodes: " << graph.size() << "\n";

    // 3. Execute selected synthesis algorithm
    if (algo == "pbmap") {
        std::cout << "  [2/4] Running PBMap: K-Feasible Cut Path-Balancing Technology Mapping...\n";
        fluxsynth::TechMapper mapper(pdk);
        mapper.map(graph);
        fluxsynth::SplitterSynthesizer splitter_synth(pdk);
        splitter_synth.synthesize(graph);

        fluxsynth::PBMapEngine pbmap(pdk);
        fluxsynth::PBMapStats pb_stats;
        pbmap.mapAndBalance(graph, &pb_stats);
        std::cout << "  [3/4] PBMap completed. Cuts evaluated: " << pb_stats.total_cuts_enumerated 
                  << ", Mapped cells: " << pb_stats.mapped_cells 
                  << ", Balancing DFFs: " << pb_stats.dffs_inserted << "\n";
    }
    else if (algo == "bdd") {
        std::cout << "  [2/4] Running BDD-to-SFQ: Asynchronous Pulse-Switch Mapping...\n";
        fluxsynth::SplitterSynthesizer splitter_synth(pdk);
        splitter_synth.synthesize(graph);

        fluxsynth::BddSFQMapper bdd_mapper(pdk);
        fluxsynth::BddStats bdd_stats;
        bdd_mapper.mapToBddSwitches(graph, &bdd_stats);
        std::cout << "  [3/4] BDD mapping completed. Asynchronous switch cells: " 
                  << bdd_stats.bdd_switches_mapped << " (Zero GLP DFFs required)\n";
    }
    else if (algo == "dsfq") {
        std::cout << "  [2/4] Running Wave-Pipelined DSFQ: Slack Balancing (tau = " 
                  << retention_ps << " ps)...\n";
        fluxsynth::TechMapper mapper(pdk);
        mapper.map(graph);
        fluxsynth::SplitterSynthesizer splitter_synth(pdk);
        splitter_synth.synthesize(graph);

        fluxsynth::DSFQConfig dsfq_cfg;
        dsfq_cfg.retention_time_ps = retention_ps;
        fluxsynth::DSFQWaveBalancer dsfq_balancer(pdk, dsfq_cfg);
        fluxsynth::DSFQStats dsfq_stats;
        dsfq_balancer.balance(graph, &dsfq_stats);
        std::cout << "  [3/4] DSFQ balancing completed. Paths within retention window: " 
                  << dsfq_stats.skews_within_tolerance 
                  << ", JTL buffers inserted: " << dsfq_stats.jtls_inserted << "\n";
    }
    else if (algo == "mig") {
        std::cout << "  [2/4] Running MIG Rewriting & AQFP 4-Phase AC Clock Scheduling...\n";
        fluxsynth::MigRewriter mig_rewriter(pdk);
        fluxsynth::MigStats mig_stats;
        mig_rewriter.rewriteAndSchedule(graph, &mig_stats);

        fluxsynth::SplitterSynthesizer splitter_synth(pdk);
        splitter_synth.synthesize(graph);

        fluxsynth::PathBalancer balancer(pdk);
        fluxsynth::BalancerStats bstats;
        balancer.balance(graph, &bstats);
        std::cout << "  [3/4] MIG & AQFP completed. MAJ3 gates: " << mig_stats.maj3_nodes_created
                  << ", Absorbed inverters: " << mig_stats.inverters_absorbed
                  << ", 4-Phase distribution: [" << mig_stats.phase_assignments[0] << ", "
                  << mig_stats.phase_assignments[1] << ", " << mig_stats.phase_assignments[2] << ", "
                  << mig_stats.phase_assignments[3] << "]\n";
    }
    else { // default: coldfux / glp baseline
        std::cout << "  [2/4] Running ColdFlux / SFQmap GLP Synchronous Baseline Flow...\n";
        fluxsynth::TechMapper mapper(pdk);
        mapper.map(graph);
        fluxsynth::SplitterSynthesizer splitter_synth(pdk);
        splitter_synth.synthesize(graph);

        fluxsynth::PathBalancer balancer(pdk);
        fluxsynth::BalancerStats bstats;
        balancer.balance(graph, &bstats);
        std::cout << "  [3/4] Path balancing completed. Inserted DFFs: " << bstats.dffs_inserted 
                  << " (Max slack: " << bstats.max_slack_resolved << " cycles).\n";
    }

    // 4. Statistics Display
    auto stats = graph.computeStats();
    if (print_stats || true) {
        std::cout << "\n=======================================================\n";
        std::cout << "             FluxSynth Synthesis Results               \n";
        std::cout << "=======================================================\n";
        std::cout << "  Algorithm:            " << algo << "\n";
        std::cout << "  Primary Inputs:       " << stats.num_pis << "\n";
        std::cout << "  Primary Outputs:      " << stats.num_pos << "\n";
        std::cout << "  Logic / Switch Gates: " << stats.num_gates << "\n";
        std::cout << "  Active Splitters:     " << stats.num_splitters << "\n";
        std::cout << "  Balancing DFFs/JTLs:  " << stats.num_dffs << "\n";
        std::cout << "  Pipeline Depth:       " << stats.logic_depth << " cycles\n";
        std::cout << "  Total Junctions:      " << stats.total_jjs << " JJs\n";
        std::cout << "  Estimated Area:       " << std::fixed << std::setprecision(1) << stats.total_area_um2 << " um^2\n";
        std::cout << "=======================================================\n\n";
    }

    // 5. Export Netlist
    bool is_verilog = (output_path.size() >= 2 && output_path.substr(output_path.size() - 2) == ".v");
    if (is_verilog) {
        fluxsynth::VerilogExporter v_exp(pdk);
        if (!v_exp.exportFile(graph, output_path)) {
            std::cerr << "Error writing structural Verilog to " << output_path << "\n";
            return 1;
        }
        std::cout << "  [OK] Exported structural Verilog to: " << output_path << "\n";
    } else {
        fluxsynth::SpiceExporter s_exp(pdk);
        if (!s_exp.exportFile(graph, output_path)) {
            std::cerr << "Error writing SPICE netlist to " << output_path << "\n";
            return 1;
        }
        std::cout << "  [OK] Exported executable JoSIM SPICE netlist to: " << output_path << "\n";
    }

    return 0;
}
