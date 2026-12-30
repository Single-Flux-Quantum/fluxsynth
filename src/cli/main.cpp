#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/yosys_json_reader.hpp"
#include "fluxsynth/verilog_parser.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/exact_retimer.hpp"
#include "fluxsynth/timing_legalizer.hpp"
#include "fluxsynth/spice_exporter.hpp"
#include "fluxsynth/verilog_exporter.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

void printUsage() {
    std::cout << "FluxSynth v2.0: Exact Network-Flow Retiming & Dual-Constraint SFQ Legalizer (C++20)\n\n"
              << "Usage: fluxsynth-cli -i <input.json|input.v> [options]\n\n"
              << "Options:\n"
              << "  -i, --input <file>     Input flat Yosys JSON (.json) or structural Verilog (.v)\n"
              << "  -o, --output <file>    Output netlist (.cir for matched-PTL JoSIM, .v for SFQ Verilog)\n"
              << "  --cec-verilog <file>   Export formal combinational equivalence Verilog for yosys-abc cec\n"
              << "  --stats-json <file>    Export structured JSON synthesis, STA, and 4.2 K power report\n"
              << "  --algo <mode>          Legalization mode:\n"
              << "                           asap     - ColdFlux GLP-ASAP (balanced binary trees, unshared DFFs)\n"
              << "                           linsplit - Tapped linear-pipeline splitters on ASAP levels\n"
              << "                           flow     - Exact native C++20 Dual Min-Cost Flow retiming + linear splitters\n"
              << "                           legal    - Full Dual-Constraint Setup (F_cap) + Hold (JTLT) legalization [default]\n"
              << "  --pdk <name>           Target PDK: mitll_sfq5ee (default), simit_nb, aist_crafts\n"
              << "  --fcap <N>             Maximum same-cycle local fanout cap (default: 4 => h_split <= 2)\n"
              << "  --no-hold-fix          Disable zero-splitter JTLT hold-time buffering (ablation mode)\n"
              << "  --tclk <ps>            Target clock period in ps for SPICE/power export (default: 50.0 = 20 GHz)\n"
              << "  --vectors <N>          Number of multi-vector stimuli in SPICE export (default: 4)\n"
              << "  --vectors-json <file>  Export stimulus vectors + golden outputs + timing window metadata\n"
              << "  --cell-inc <path>      Cell library .inc path in exported SPICE deck (default: mitll_sfq5ee_cells.inc)\n"
              << "  -h, --help             Display this help message\n";
}

int main(int argc, char** argv) {
    std::string input_path;
    std::string output_path;
    std::string cec_path;
    std::string stats_json_path;
    std::string vectors_json_path;
    std::string pdk_name = "mitll_sfq5ee";
    std::string algo = "legal";
    std::string cell_inc = "mitll_sfq5ee_cells.inc";
    uint32_t fcap = 4;
    uint32_t num_vectors = 4;
    bool enable_hold = true;
    double tclk_ps = 50.0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-i" || arg == "--input") && i + 1 < argc) input_path = argv[++i];
        else if ((arg == "-o" || arg == "--output") && i + 1 < argc) output_path = argv[++i];
        else if (arg == "--cec-verilog" && i + 1 < argc) cec_path = argv[++i];
        else if (arg == "--stats-json" && i + 1 < argc) stats_json_path = argv[++i];
        else if (arg == "--vectors-json" && i + 1 < argc) vectors_json_path = argv[++i];
        else if (arg == "--pdk" && i + 1 < argc) pdk_name = argv[++i];
        else if (arg == "--algo" && i + 1 < argc) algo = argv[++i];
        else if (arg == "--cell-inc" && i + 1 < argc) cell_inc = argv[++i];
        else if (arg == "--fcap" && i + 1 < argc) fcap = static_cast<uint32_t>(std::stoul(argv[++i]));
        else if (arg == "--vectors" && i + 1 < argc) num_vectors = static_cast<uint32_t>(std::stoul(argv[++i]));
        else if (arg == "--no-hold-fix") enable_hold = false;
        else if (arg == "--tclk" && i + 1 < argc) tclk_ps = std::stod(argv[++i]);
        else if (arg == "-h" || arg == "--help") { printUsage(); return 0; }
    }

    if (input_path.empty()) {
        std::cerr << "Error: missing -i <input.json|input.v>. Run with -h for help.\n";
        return 1;
    }

    fluxsynth::PDKType pdk_type = fluxsynth::PDKType::MITLL_SFQ5EE;
    if (pdk_name == "aist_crafts") pdk_type = fluxsynth::PDKType::AIST_CRAFTS;
    else if (pdk_name == "simit_nb") pdk_type = fluxsynth::PDKType::SIMIT_NB;
    fluxsynth::PDKLibrary pdk(pdk_type);

    fluxsynth::CircuitGraph input_dag;
    bool is_json = (input_path.size() >= 5 && input_path.substr(input_path.size() - 5) == ".json");
    if (is_json) {
        fluxsynth::YosysJsonReader reader;
        if (!reader.readFile(input_path, input_dag)) {
            std::cerr << "Error reading Yosys JSON: " << reader.getLastError() << "\n";
            return 1;
        }
    } else {
        fluxsynth::VerilogParser parser;
        if (!parser.parseFile(input_path, input_dag)) {
            std::cerr << "Error parsing Verilog: " << parser.getLastError() << "\n";
            return 1;
        }
    }

    fluxsynth::LegalizationConfig cfg;
    if (algo == "asap" || algo == "coldflux") cfg.mode = fluxsynth::LegalizationMode::GLP_ASAP;
    else if (algo == "linsplit") cfg.mode = fluxsynth::LegalizationMode::LIN_SPLIT_ASAP;
    else if (algo == "flow") cfg.mode = fluxsynth::LegalizationMode::EXACT_FLOW;
    else cfg.mode = fluxsynth::LegalizationMode::DUAL_LEGAL;
    cfg.fanout_cap = fcap;
    cfg.enable_hold_fix = enable_hold;
    cfg.target_fclk_ghz = 1000.0 / tclk_ps;

    fluxsynth::PhysicalLegalizer legalizer(pdk);
    fluxsynth::CircuitGraph legalized;
    fluxsynth::LegalizationReport rep;
    if (!legalizer.legalize(input_dag, legalized, cfg, &rep)) {
        std::cerr << "Error: physical legalization failed.\n";
        return 1;
    }

    if (!rep.combinational_equiv_verified) {
        std::cerr << "FATAL: Internal 64-vector Boolean equivalence verification FAILED!\n";
        return 2;
    }

    std::cout << "================================================================\n";
    std::cout << " FluxSynth v2.0 Synthesis & Physical Timing Legalization Report\n";
    std::cout << "================================================================\n";
    std::cout << "  Circuit / PDK         : " << legalized.getName() << " / " << pdk.getName() << "\n";
    std::cout << "  Mode                  : " << algo << " (F_cap=" << fcap << ", hold_fix=" << (enable_hold ? "on" : "off") << ")\n";
    std::cout << "  PIs / POs             : " << rep.stats.num_pis << " / " << rep.stats.num_pos << "\n";
    std::cout << "  Logic Gates           : " << rep.logic_gates << "\n";
    std::cout << "  Active Splitters      : " << rep.splitters << "\n";
    std::cout << "  Balancing DFFs (Buf)  : " << rep.bal_dffs << " (" << rep.buf_dffs << ")\n";
    std::cout << "  Arch. RTL DFFs        : " << rep.arch_dffs << "\n";
    std::cout << "  Hold JTLT Buffers     : " << rep.jtl_hold_buffers << "\n";
    std::cout << "  Pipeline Depth        : " << rep.depth_cycles << " cycles\n";
    std::cout << "  Core JJs / Clk JJs    : " << rep.stats.core_jjs << " / " << rep.stats.clk_tree_jjs << "\n";
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "  4.2K Power (Core/Tot) : " << rep.stats.core_power_mw << " / " << rep.stats.total_power_mw << " mW\n";
    std::cout << std::setprecision(2);
    std::cout << "  Max Local Fanout (h)  : " << rep.max_local_fanout << " (h_split <= " << rep.max_splitter_depth << ")\n";
    std::cout << "  Worst Setup / f_max   : " << rep.worst_setup_path_ps << " ps / " << rep.predicted_fmax_ghz << " GHz\n";
    std::cout << "  Hold Viols Rem (Fixed): " << rep.remaining_hold_violations << " (" << rep.hold_violations_fixed << " fixed)\n";
    std::cout << "  Strong Duality / Equiv: " << (rep.strong_duality_verified ? "EXACT" : "APPROX")
              << " / " << (rep.combinational_equiv_verified ? "PASS(64v)" : "FAIL") << "\n";
    std::cout << "  Runtime (Retimer/Tot) : " << rep.retimer_ms << " / " << rep.total_ms << " ms\n";
    std::cout << "================================================================\n";

    if (!stats_json_path.empty()) {
        std::ofstream jf(stats_json_path);
        jf << std::fixed << std::setprecision(4);
        jf << "{\n"
           << "  \"module\": \"" << legalized.getName() << "\",\n"
           << "  \"pdk\": \"" << pdk.getName() << "\",\n"
           << "  \"algo\": \"" << algo << "\",\n"
           << "  \"f_cap\": " << fcap << ",\n"
           << "  \"hold_fix\": " << (enable_hold ? "true" : "false") << ",\n"
           << "  \"pis\": " << rep.stats.num_pis << ",\n"
           << "  \"pos\": " << rep.stats.num_pos << ",\n"
           << "  \"logic_gates\": " << rep.logic_gates << ",\n"
           << "  \"splitters\": " << rep.splitters << ",\n"
           << "  \"bal_dffs\": " << rep.bal_dffs << ",\n"
           << "  \"buf_dffs\": " << rep.buf_dffs << ",\n"
           << "  \"arch_dffs\": " << rep.arch_dffs << ",\n"
           << "  \"jtl_hold_buffers\": " << rep.jtl_hold_buffers << ",\n"
           << "  \"depth_cycles\": " << rep.depth_cycles << ",\n"
           << "  \"core_jjs\": " << rep.stats.core_jjs << ",\n"
           << "  \"clk_tree_jjs\": " << rep.stats.clk_tree_jjs << ",\n"
           << "  \"total_jjs_with_clk\": " << (rep.stats.core_jjs + rep.stats.clk_tree_jjs) << ",\n"
           << "  \"area_um2\": " << rep.stats.total_area_um2 << ",\n"
           << "  \"core_power_mw\": " << rep.stats.core_power_mw << ",\n"
           << "  \"clk_power_mw\": " << rep.stats.clk_power_mw << ",\n"
           << "  \"total_power_mw\": " << rep.stats.total_power_mw << ",\n"
           << "  \"setup_cap_iters\": " << rep.setup_cap_iters << ",\n"
           << "  \"max_local_fanout\": " << rep.max_local_fanout << ",\n"
           << "  \"max_splitter_depth\": " << rep.max_splitter_depth << ",\n"
           << "  \"hold_violations_fixed\": " << rep.hold_violations_fixed << ",\n"
           << "  \"remaining_hold_violations\": " << rep.remaining_hold_violations << ",\n"
           << "  \"worst_setup_path_ps\": " << rep.worst_setup_path_ps << ",\n"
           << "  \"predicted_fmax_ghz\": " << rep.predicted_fmax_ghz << ",\n"
           << "  \"worst_hold_slack_ps\": " << rep.worst_hold_slack_ps << ",\n"
           << "  \"strong_duality_verified\": " << (rep.strong_duality_verified ? "true" : "false") << ",\n"
           << "  \"combinational_equiv_verified\": " << (rep.combinational_equiv_verified ? "true" : "false") << ",\n"
           << "  \"retimer_ms\": " << rep.retimer_ms << ",\n"
           << "  \"total_ms\": " << rep.total_ms << "\n"
           << "}\n";
    }

    if (!cec_path.empty()) {
        fluxsynth::VerilogExporter vexp(pdk);
        if (!vexp.exportCecFile(legalized, cec_path)) {
            std::cerr << "Error writing CEC Verilog: " << cec_path << "\n";
            return 1;
        }
    }

    if (!output_path.empty()) {
        bool out_v = (output_path.size() >= 2 && output_path.substr(output_path.size() - 2) == ".v");
        if (out_v) {
            fluxsynth::VerilogExporter vexp(pdk);
            if (!vexp.exportFile(legalized, output_path)) {
                std::cerr << "Error writing structural Verilog: " << output_path << "\n";
                return 1;
            }
        } else {
            fluxsynth::SpiceExporter sexp(pdk);
            fluxsynth::SpiceExportOptions sopt;
            sopt.clock_period_ps = tclk_ps;
            sopt.cell_inc_path = cell_inc;
            sopt.num_auto_vectors = num_vectors;
            sopt.test_vectors = fluxsynth::SpiceExporter::generateTestVectors(legalized.getPIs().size(), num_vectors);
            if (!sexp.exportFile(legalized, output_path, sopt)) {
                std::cerr << "Error writing SPICE netlist: " << output_path << "\n";
                return 1;
            }
            if (!vectors_json_path.empty()) {
                std::ofstream vf(vectors_json_path);
                double t_db = 20.0;
                double t_cb = t_db + std::max(18.0, 0.55 * tclk_ps);
                vf << std::fixed << std::setprecision(4);
                vf << "{\n"
                   << "  \"module\": \"" << legalized.getName() << "\",\n"
                   << "  \"depth_cycles\": " << rep.depth_cycles << ",\n"
                   << "  \"warmup_cycles\": " << sopt.warmup_cycles << ",\n"
                   << "  \"t_db_ps\": " << t_db << ",\n"
                   << "  \"t_cb_ps\": " << t_cb << ",\n"
                   << "  \"Tclk_ps\": " << tclk_ps << ",\n"
                   << "  \"pi_names\": [";
                for (size_t i = 0; i < legalized.getPIs().size(); ++i) {
                    vf << (i ? ", " : "") << "\"" << legalized.getNode(legalized.getPIs()[i]).name << "\"";
                }
                vf << "],\n  \"po_names\": [";
                for (size_t i = 0; i < legalized.getPOs().size(); ++i) {
                    vf << (i ? ", " : "") << "\"" << legalized.getNode(legalized.getPOs()[i]).name << "\"";
                }
                vf << "],\n  \"vectors\": [\n";
                for (size_t vi = 0; vi < sopt.test_vectors.size(); ++vi) {
                    auto gold = input_dag.evaluateCombinational(sopt.test_vectors[vi]);
                    vf << "    {\"in\": [";
                    for (size_t i = 0; i < sopt.test_vectors[vi].size(); ++i) vf << (i ? "," : "") << int(sopt.test_vectors[vi][i]);
                    vf << "], \"golden\": [";
                    for (size_t i = 0; i < gold.size(); ++i) vf << (i ? "," : "") << int(gold[i]);
                    vf << "]}" << (vi + 1 < sopt.test_vectors.size() ? "," : "") << "\n";
                }
                vf << "  ]\n}\n";
            }
        }
    }

    return 0;
}
