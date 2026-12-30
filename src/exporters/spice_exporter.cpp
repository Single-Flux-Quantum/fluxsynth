#include "fluxsynth/spice_exporter.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <unordered_map>

namespace fluxsynth {

namespace {

std::string sanitize(std::string s) {
    for (char& c : s) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
    }
    return s;
}

std::string makePwl(const std::vector<uint8_t>& bits, double t_base, double t_clk, double t_stop) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "pwl(0.00p 0";
    for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i]) {
            double t0 = t_base + static_cast<double>(i) * t_clk;
            ss << " " << t0 << "p 0 "
               << (t0 + 0.5) << "p 1.8m "
               << (t0 + 1.5) << "p 1.8m "
               << (t0 + 2.0) << "p 0";
        }
    }
    ss << " " << t_stop << "p 0)";
    return ss.str();
}

} // namespace

std::vector<std::vector<uint8_t>> SpiceExporter::generateTestVectors(size_t n_pi, uint32_t n_vecs) {
    std::vector<std::vector<uint8_t>> vecs;
    if (n_pi <= 10 && (1u << n_pi) <= n_vecs) {
        uint32_t tot = 1u << n_pi;
        vecs.reserve(tot);
        for (uint32_t mask = 0; mask < tot; ++mask) {
            std::vector<uint8_t> v(n_pi, 0);
            for (size_t i = 0; i < n_pi; ++i) v[i] = static_cast<uint8_t>((mask >> i) & 1u);
            vecs.push_back(std::move(v));
        }
        return vecs;
    }
    vecs.reserve(n_vecs);
    if (n_vecs >= 1) vecs.emplace_back(n_pi, 0);
    if (n_vecs >= 2) vecs.emplace_back(n_pi, 1);
    if (n_vecs >= 3) {
        std::vector<uint8_t> v(n_pi, 0);
        for (size_t i = 0; i < n_pi; ++i) v[i] = static_cast<uint8_t>(i & 1u);
        vecs.push_back(std::move(v));
    }
    if (n_vecs >= 4) {
        std::vector<uint8_t> v(n_pi, 0);
        for (size_t i = 0; i < n_pi; ++i) v[i] = static_cast<uint8_t>((i + 1) & 1u);
        vecs.push_back(std::move(v));
    }
    std::mt19937 rng(2026);
    while (vecs.size() < n_vecs) {
        std::vector<uint8_t> v(n_pi, 0);
        for (size_t i = 0; i < n_pi; ++i) v[i] = static_cast<uint8_t>(rng() & 1u);
        vecs.push_back(std::move(v));
    }
    return vecs;
}

bool SpiceExporter::exportFile(const CircuitGraph& graph,
                               const std::string& filepath,
                               const SpiceExportOptions& options) const {
    std::ofstream out(filepath);
    if (!out.is_open()) return false;
    out << exportString(graph, options);
    return true;
}

std::string SpiceExporter::exportString(const CircuitGraph& graph,
                                        const SpiceExportOptions& options) const {
    std::ostringstream ss;
    GraphStats stats = graph.computeStats(&pdk_, 1000.0 / options.clock_period_ps);
    const uint32_t D_max = stats.logic_depth;
    const size_t n_pi = graph.getPIs().size();

    // Build test vectors (warmup + stimulus + flush)
    std::vector<std::vector<uint8_t>> vecs = options.test_vectors.empty()
        ? generateTestVectors(n_pi, options.num_auto_vectors)
        : options.test_vectors;

    const uint32_t flush = D_max + options.flush_extra_cycles;
    std::vector<std::vector<uint8_t>> all_vecs;
    all_vecs.reserve(options.warmup_cycles + vecs.size() + flush);
    for (uint32_t w = 0; w < options.warmup_cycles; ++w) all_vecs.emplace_back(n_pi, 0);
    for (const auto& v : vecs) all_vecs.push_back(v);
    for (uint32_t f = 0; f < flush; ++f) all_vecs.emplace_back(n_pi, 0);

    const size_t n_cyc = all_vecs.size();
    const double t_clk = options.clock_period_ps;
    const double t_db = 20.0;
    const double t_cb = t_db + std::max(18.0, 0.55 * t_clk);
    const double t_stop = t_cb + static_cast<double>(n_cyc + 2) * t_clk;

    ss << "* FluxSynth v2.0 Matched-PTL JoSIM SPICE Netlist (C++20 Engine)\n";
    ss << "* Circuit: " << graph.getName() << " | PDK: " << pdk_.getName() << "\n";
    ss << "* Gates: " << stats.num_gates << " | Splitters: " << stats.num_splitters
       << " | Bal DFFs: " << stats.num_bal_dffs << " (Buf: " << stats.num_buf_dffs << ")"
       << " | Hold JTLs: " << stats.num_jtls << " | Core JJs: " << stats.core_jjs << "\n";
    ss << "* Pipeline Depth: " << D_max << " cycles | f_clk: "
       << std::fixed << std::setprecision(1) << (1000.0 / t_clk) << " GHz (T_clk = " << t_clk << " ps)\n";
    ss << "************************************************************************\n\n";

    ss << ".include " << options.cell_inc_path << "\n";
    ss << std::fixed << std::setprecision(1);
    ss << ".tran 0.25p " << t_stop << "p 0 0.25p\n\n";

    // Shared clock voltage reference (each clocked cell gets an isolated 2.0 Ohm + JTLT shaper)
    std::vector<uint8_t> clk_bits(n_cyc + 1, 1);
    ss << "* Matched Clock Reference & Per-Cell Shapers\n";
    ss << "VCLK clk_src 0 " << makePwl(clk_bits, t_cb, t_clk, t_stop) << "\n\n";

    uint32_t clk_id = 0;
    auto emitClock = [&]() -> std::string {
        uint32_t c = clk_id++;
        ss << "RCK_" << c << " clk_src cks_" << c << " 2.0\n";
        ss << "XCK_" << c << " cks_" << c << " clk_" << c << " JTLT\n";
        return "clk_" + std::to_string(c);
    };

    // Primary Input matched 2.0 Ohm + JTLT pulse shapers
    ss << "* Primary Input Matched PTL Pulse Shapers\n";
    for (size_t pi_i = 0; pi_i < n_pi; ++pi_i) {
        uint32_t pid = graph.getPIs()[pi_i];
        std::vector<uint8_t> bits(n_cyc, 0);
        for (size_t c = 0; c < n_cyc; ++c) bits[c] = all_vecs[c][pi_i];
        ss << "* PI[" << pi_i << "]: " << graph.getNode(pid).name << "\n";
        ss << "V_PI_" << pid << " vpi_" << pid << " 0 " << makePwl(bits, t_db, t_clk, t_stop) << "\n";
        ss << "R_PI_" << pid << " vpi_" << pid << " spi_" << pid << " 2.0\n";
        ss << "X_PI_" << pid << " spi_" << pid << " net_" << pid << " JTLT\n";
    }

    // Constant nodes if present
    for (size_t i = 0; i < graph.size(); ++i) {
        const auto& n = graph.getNode(static_cast<uint32_t>(i));
        if (n.type == NodeType::CONST_0 || n.type == NodeType::CONST_1) {
            std::vector<uint8_t> bits(n_cyc, n.type == NodeType::CONST_1 ? 1 : 0);
            ss << "V_C_" << n.id << " vc_" << n.id << " 0 " << makePwl(bits, t_db, t_clk, t_stop) << "\n";
            ss << "R_C_" << n.id << " vc_" << n.id << " sc_" << n.id << " 2.0\n";
            ss << "X_C_" << n.id << " sc_" << n.id << " net_" << n.id << " JTLT\n";
        }
    }
    ss << "\n";

    // Deterministic unique port allocator for SPLIT outputs (_q1 then _q2)
    std::unordered_map<uint32_t, uint32_t> split_port_idx;
    auto resolveInputNet = [&](uint32_t drv_id) -> std::string {
        const auto& drv = graph.getNode(drv_id);
        if (drv.type == NodeType::SPLIT) {
            uint32_t p = split_port_idx[drv_id]++;
            return "net_" + std::to_string(drv_id) + (p == 0 ? "_q1" : "_q2");
        }
        return "net_" + std::to_string(drv_id);
    };

    // Emit all active cell instances in topological order
    std::vector<uint32_t> topo;
    graph.topologicalSort(topo);

    ss << "* Synthesized & Legalized SFQ Standard Cells\n";
    for (uint32_t id : topo) {
        const auto& n = graph.getNode(id);
        if (n.type == NodeType::PI || n.type == NodeType::PO ||
            n.type == NodeType::CONST_0 || n.type == NodeType::CONST_1 ||
            n.type == NodeType::WIRE) {
            continue;
        }
        std::string iname = "X_" + std::to_string(id) + "_" + sanitize(n.name);
        std::string onet = "net_" + std::to_string(id);
        std::string cell = n.mapped_cell.empty() ? (pdk_.getCell(n.type) ? pdk_.getCell(n.type)->name : "DFFT") : n.mapped_cell;

        if (n.type == NodeType::SPLIT) {
            std::string inet = n.fanin.empty() ? "0" : resolveInputNet(n.fanin[0]);
            ss << iname << " " << inet << " " << onet << "_q1 " << onet << "_q2 " << cell << "\n";
        } else if (n.type == NodeType::JTL) {
            std::string inet = n.fanin.empty() ? "0" : resolveInputNet(n.fanin[0]);
            ss << iname << " " << inet << " " << onet << " " << cell << "\n";
        } else if (n.type == NodeType::DFF || n.type == NodeType::BUF_DFF ||
                   n.type == NodeType::ARCH_DFF || n.type == NodeType::NOT) {
            std::string inet = n.fanin.empty() ? "0" : resolveInputNet(n.fanin[0]);
            std::string ck = emitClock();
            ss << iname << " " << inet << " " << ck << " " << onet << " " << cell << "\n";
        } else if (n.type == NodeType::AND2 || n.type == NodeType::OR2 ||
                   n.type == NodeType::XOR2 || n.type == NodeType::XNOR2) {
            std::string in1 = (n.fanin.size() > 0) ? resolveInputNet(n.fanin[0]) : "0";
            std::string in2 = (n.fanin.size() > 1) ? resolveInputNet(n.fanin[1]) : "0";
            std::string ck = emitClock();
            ss << iname << " " << in1 << " " << in2 << " " << ck << " " << onet << " " << cell << "\n";
        }
    }

    // Terminate any unused second port of a SPLIT cleanly with 2.0 Ohm
    for (uint32_t id : topo) {
        if (graph.getNode(id).type == NodeType::SPLIT) {
            uint32_t used = split_port_idx[id];
            if (used < 1) ss << "R_DUM_" << id << "_1 net_" << id << "_q1 0 2.0\n";
            if (used < 2) ss << "R_DUM_" << id << "_2 net_" << id << "_q2 0 2.0\n";
        }
    }
    ss << "\n";

    // Matched 2.0 Ohm + JTLT_PROBE Output Monitors and .print NODEV statements
    ss << "* Matched PTL Output Receivers & Fluxon Integration Probes\n";
    if (clk_id > 0) {
        ss << ".print NODEV clk_0 0\n";
    }
    for (size_t pidx = 0; pidx < graph.getPOs().size(); ++pidx) {
        uint32_t po_id = graph.getPOs()[pidx];
        const auto& po = graph.getNode(po_id);
        std::string inet = po.fanin.empty() ? "0" : resolveInputNet(po.fanin[0]);
        ss << "* PO[" << pidx << "]: " << po.name << "\n";
        if (options.include_probe_subckt) {
            ss << "XO_" << pidx << " " << inet << " b_po_" << pidx
               << " load_po_" << pidx << " jj_po_" << pidx << " 0 JTLT_PROBE\n";
            ss << "RO_" << pidx << " load_po_" << pidx << " 0 2.0\n";
            ss << ".print NODEV jj_po_" << pidx << " 0\n";
        } else {
            ss << "XO_" << pidx << " " << inet << " load_po_" << pidx << " JTLT\n";
            ss << "RO_" << pidx << " load_po_" << pidx << " 0 2.0\n";
            ss << ".print NODEV load_po_" << pidx << " 0\n";
        }
    }
    ss << "\n.end\n";
    return ss.str();
}

} // namespace fluxsynth
