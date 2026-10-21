#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/verilog_parser.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/tech_mapper.hpp"
#include "fluxsynth/splitter_synthesizer.hpp"
#include "fluxsynth/path_balancer.hpp"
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
              << "  --pdk <name>           Target PDK: mitll_sfq5ee (default), aist_crafts, simit_nb\n"
              << "  --balance <mode>       Path balancing: glp (default), none\n"
              << "  -w, --width <val>      Set parameter DATA_WIDTH (default: 8)\n"
              << "  --stats                Print detailed circuit and pipeline statistics\n"
              << "  -h, --help             Display this help message\n";
}

int main(int argc, char** argv) {
    std::string input_path;
    std::string output_path;
    std::string pdk_name = "mitll_sfq5ee";
    std::string balance_mode = "glp";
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
        } else if (arg == "--balance" && i + 1 < argc) {
            balance_mode = argv[++i];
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

    std::cout << "[FluxSynth] Starting Superconducting Logic Synthesis...\n";
    std::cout << "  -> Input:        " << input_path << "\n";
    std::cout << "  -> Target PDK:   " << pdk.getName() << "\n";
    std::cout << "  -> DATA_WIDTH:   " << data_width << "\n";
    std::cout << "  -> Balance Mode: " << balance_mode << "\n";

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

    // 3. Map to PDK Cells
    fluxsynth::TechMapper mapper(pdk);
    mapper.map(graph);
    std::cout << "  [2/4] Technology mapping completed for " << pdk.getName() << ".\n";

    // 4. Synthesize Active Splitters for Fan-out = 1
    fluxsynth::SplitterSynthesizer splitter_synth(pdk);
    splitter_synth.synthesize(graph);
    std::cout << "  [3/4] Active binary splitter trees inserted (Fanout = 1 enforced).\n";

    // 5. Gate-Level Pipelining (GLP) Path Balancing
    if (balance_mode == "glp") {
        fluxsynth::PathBalancer balancer(pdk);
        fluxsynth::BalancerStats bstats;
        balancer.balance(graph, &bstats);
        std::cout << "  [4/4] Path balancing completed. Inserted DFFs: " << bstats.dffs_inserted 
                  << " (Max slack: " << bstats.max_slack_resolved << " cycles).\n";
    }

    // 6. Statistics
    auto stats = graph.computeStats();
    if (print_stats || true) {
        std::cout << "\n=======================================================\n";
        std::cout << "             FluxSynth Synthesis Results               \n";
        std::cout << "=======================================================\n";
        std::cout << "  Primary Inputs:       " << stats.num_pis << "\n";
        std::cout << "  Primary Outputs:      " << stats.num_pos << "\n";
        std::cout << "  Logic Gates:          " << stats.num_gates << "\n";
        std::cout << "  Active Splitters:     " << stats.num_splitters << "\n";
        std::cout << "  Balancing DFFs:       " << stats.num_dffs << "\n";
        std::cout << "  Pipeline Depth (GLP): " << stats.logic_depth << " clock cycles\n";
        std::cout << "  Total Junctions:      " << stats.total_jjs << " JJs\n";
        std::cout << "  Estimated Area:       " << std::fixed << std::setprecision(1) << stats.total_area_um2 << " um^2\n";
        std::cout << "=======================================================\n\n";
    }

    // 7. Export Result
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
