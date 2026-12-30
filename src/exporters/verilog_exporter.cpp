#include "fluxsynth/verilog_exporter.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace fluxsynth {

namespace {

std::string cleanId(std::string s) {
    if (s.empty()) return "w_empty";
    for (char& c : s) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') c = '_';
    }
    if (std::isdigit(static_cast<unsigned char>(s[0]))) s = "n_" + s;
    return s;
}

} // namespace

bool VerilogExporter::exportFile(const CircuitGraph& graph, const std::string& filepath) const {
    std::ofstream out(filepath);
    if (!out.is_open()) return false;
    out << exportString(graph);
    return true;
}

bool VerilogExporter::exportCecFile(const CircuitGraph& graph, const std::string& filepath) const {
    std::ofstream out(filepath);
    if (!out.is_open()) return false;
    out << exportCecString(graph);
    return true;
}

std::string VerilogExporter::exportString(const CircuitGraph& graph) const {
    std::ostringstream ss;
    GraphStats stats = graph.computeStats(&pdk_);
    ss << "// FluxSynth v2.0 Structural SFQ Verilog Netlist\n";
    ss << "// Module: " << graph.getName() << " | PDK: " << pdk_.getName() << "\n";
    ss << "// Gates: " << stats.num_gates << " | Splitters: " << stats.num_splitters
       << " | Bal DFFs: " << stats.num_bal_dffs << " | Hold JTLs: " << stats.num_jtls
       << " | Depth: " << stats.logic_depth << " | Core JJs: " << stats.core_jjs << "\n\n";

    std::string mname = cleanId(graph.getName());
    ss << "module " << mname << " (\n  input wire clk";
    for (uint32_t pi : graph.getPIs()) ss << ",\n  input wire " << cleanId(graph.getNode(pi).name);
    for (uint32_t po : graph.getPOs()) ss << ",\n  output wire " << cleanId(graph.getNode(po).name);
    ss << "\n);\n\n";

    std::vector<uint32_t> topo;
    graph.topologicalSort(topo);

    // Declare internal nets
    for (uint32_t id : topo) {
        const auto& n = graph.getNode(id);
        if (n.type == NodeType::PI || n.type == NodeType::PO || n.type == NodeType::WIRE) continue;
        if (n.type == NodeType::SPLIT) {
            ss << "  wire w_" << id << "_q1, w_" << id << "_q2;\n";
        } else {
            ss << "  wire w_" << id << ";\n";
        }
    }
    ss << "\n";

    std::unordered_map<uint32_t, uint32_t> split_port_idx;
    auto netOf = [&](uint32_t drv_id) -> std::string {
        const auto& drv = graph.getNode(drv_id);
        if (drv.type == NodeType::PI) return cleanId(drv.name);
        if (drv.type == NodeType::CONST_0) return "1'b0";
        if (drv.type == NodeType::CONST_1) return "1'b1";
        if (drv.type == NodeType::SPLIT) {
            uint32_t p = split_port_idx[drv_id]++;
            return "w_" + std::to_string(drv_id) + (p == 0 ? "_q1" : "_q2");
        }
        return "w_" + std::to_string(drv_id);
    };

    for (uint32_t id : topo) {
        const auto& n = graph.getNode(id);
        if (n.type == NodeType::PI || n.type == NodeType::PO ||
            n.type == NodeType::CONST_0 || n.type == NodeType::CONST_1 ||
            n.type == NodeType::WIRE) continue;
        std::string cell = n.mapped_cell.empty() ? (pdk_.getCell(n.type) ? pdk_.getCell(n.type)->name : "DFFT") : n.mapped_cell;
        std::string iname = "u_" + std::to_string(id);
        if (n.type == NodeType::SPLIT) {
            ss << "  " << cell << " " << iname << " (.A(" << netOf(n.fanin[0])
               << "), .Q1(w_" << id << "_q1), .Q2(w_" << id << "_q2));\n";
        } else if (n.type == NodeType::JTL) {
            ss << "  " << cell << " " << iname << " (.A(" << netOf(n.fanin[0]) << "), .Q(w_" << id << "));\n";
        } else if (n.type == NodeType::DFF || n.type == NodeType::BUF_DFF || n.type == NodeType::ARCH_DFF) {
            ss << "  " << cell << " " << iname << " (.D(" << netOf(n.fanin[0]) << "), .CLK(clk), .Q(w_" << id << "));\n";
        } else if (n.type == NodeType::NOT) {
            ss << "  " << cell << " " << iname << " (.A(" << netOf(n.fanin[0]) << "), .CLK(clk), .Q(w_" << id << "));\n";
        } else {
            ss << "  " << cell << " " << iname << " (.A(" << netOf(n.fanin[0])
               << "), .B(" << netOf(n.fanin[1]) << "), .CLK(clk), .Q(w_" << id << "));\n";
        }
    }
    ss << "\n";
    for (uint32_t po_id : graph.getPOs()) {
        const auto& po = graph.getNode(po_id);
        ss << "  assign " << cleanId(po.name) << " = " << (po.fanin.empty() ? "1'b0" : netOf(po.fanin[0])) << ";\n";
    }
    ss << "endmodule\n";
    return ss.str();
}

std::string VerilogExporter::exportCecString(const CircuitGraph& graph) const {
    std::ostringstream ss;
    std::string mname = cleanId(graph.getName());
    ss << "// FluxSynth v2.0 Formal Combinational Equivalence Checking (CEC) Netlist\n";
    ss << "module " << mname << " (\n";
    bool first = true;
    for (uint32_t pi : graph.getPIs()) {
        ss << (first ? "" : ",\n") << "  input wire " << cleanId(graph.getNode(pi).name);
        first = false;
    }
    for (uint32_t po : graph.getPOs()) {
        ss << (first ? "" : ",\n") << "  output wire " << cleanId(graph.getNode(po).name);
        first = false;
    }
    ss << "\n);\n";

    std::vector<uint32_t> topo;
    graph.topologicalSort(topo);

    auto netOf = [&](uint32_t drv_id) -> std::string {
        const auto& drv = graph.getNode(drv_id);
        if (drv.type == NodeType::PI) return cleanId(drv.name);
        if (drv.type == NodeType::CONST_0) return "1'b0";
        if (drv.type == NodeType::CONST_1) return "1'b1";
        return "w_" + std::to_string(drv_id);
    };

    for (uint32_t id : topo) {
        const auto& n = graph.getNode(id);
        if (n.type == NodeType::PI || n.type == NodeType::PO ||
            n.type == NodeType::CONST_0 || n.type == NodeType::CONST_1 ||
            n.type == NodeType::WIRE) continue;
        ss << "  wire w_" << id << ";\n";
    }

    for (uint32_t id : topo) {
        const auto& n = graph.getNode(id);
        if (n.type == NodeType::PI || n.type == NodeType::PO ||
            n.type == NodeType::CONST_0 || n.type == NodeType::CONST_1 ||
            n.type == NodeType::WIRE) continue;
        if (n.type == NodeType::SPLIT || n.type == NodeType::JTL ||
            n.type == NodeType::DFF || n.type == NodeType::BUF_DFF || n.type == NodeType::ARCH_DFF) {
            ss << "  assign w_" << id << " = " << (n.fanin.empty() ? "1'b0" : netOf(n.fanin[0])) << ";\n";
        } else if (n.type == NodeType::NOT) {
            ss << "  assign w_" << id << " = ~" << netOf(n.fanin[0]) << ";\n";
        } else if (n.type == NodeType::AND2) {
            ss << "  assign w_" << id << " = " << netOf(n.fanin[0]) << " & " << netOf(n.fanin[1]) << ";\n";
        } else if (n.type == NodeType::OR2) {
            ss << "  assign w_" << id << " = " << netOf(n.fanin[0]) << " | " << netOf(n.fanin[1]) << ";\n";
        } else if (n.type == NodeType::XOR2) {
            ss << "  assign w_" << id << " = " << netOf(n.fanin[0]) << " ^ " << netOf(n.fanin[1]) << ";\n";
        } else if (n.type == NodeType::XNOR2) {
            ss << "  assign w_" << id << " = ~(" << netOf(n.fanin[0]) << " ^ " << netOf(n.fanin[1]) << ");\n";
        }
    }

    for (uint32_t po_id : graph.getPOs()) {
        const auto& po = graph.getNode(po_id);
        ss << "  assign " << cleanId(po.name) << " = " << (po.fanin.empty() ? "1'b0" : netOf(po.fanin[0])) << ";\n";
    }
    ss << "endmodule\n";
    return ss.str();
}

} // namespace fluxsynth
