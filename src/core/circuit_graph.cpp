#include "fluxsynth/circuit_graph.hpp"
#include <algorithm>
#include <queue>
#include <sstream>

namespace fluxsynth {

uint32_t CircuitGraph::addNode(NodeType type, const std::string& name) {
    uint32_t id = static_cast<uint32_t>(nodes_.size());
    LogicNode node;
    node.id = id;
    node.type = type;
    node.name = name.empty() ? ("node_" + std::to_string(id)) : name;

    nodes_.push_back(std::move(node));
    name_to_id_[nodes_[id].name] = id;
    return id;
}

uint32_t CircuitGraph::addPI(const std::string& name) {
    uint32_t id = addNode(NodeType::PI, name);
    primary_inputs_.push_back(id);
    return id;
}

uint32_t CircuitGraph::addPO(const std::string& name, uint32_t driver_id) {
    uint32_t id = addNode(NodeType::PO, name);
    primary_outputs_.push_back(id);
    addEdge(driver_id, id);
    return id;
}

void CircuitGraph::addEdge(uint32_t src_id, uint32_t dst_id) {
    if (src_id >= nodes_.size() || dst_id >= nodes_.size()) return;
    // Allow duplicate fanins (e.g. XOR(a, a) or AND(a, a) if ever present) ONLY via fanin list,
    // while keeping fanout unique? Wait: for 2-input gates, preserving exact fanin order/arity is essential!
    auto& src = nodes_[src_id];
    auto& dst = nodes_[dst_id];
    dst.fanin.push_back(src_id);
    src.fanout.push_back(dst_id);
}

void CircuitGraph::removeEdge(uint32_t src_id, uint32_t dst_id) {
    if (src_id >= nodes_.size() || dst_id >= nodes_.size()) return;
    auto& src = nodes_[src_id];
    auto& dst = nodes_[dst_id];
    auto it_out = std::find(src.fanout.begin(), src.fanout.end(), dst_id);
    if (it_out != src.fanout.end()) src.fanout.erase(it_out);
    auto it_in = std::find(dst.fanin.begin(), dst.fanin.end(), src_id);
    if (it_in != dst.fanin.end()) dst.fanin.erase(it_in);
}

void CircuitGraph::clearFanin(uint32_t dst_id) {
    if (dst_id >= nodes_.size()) return;
    auto fanins = nodes_[dst_id].fanin;
    for (uint32_t src_id : fanins) {
        removeEdge(src_id, dst_id);
    }
}

std::optional<uint32_t> CircuitGraph::findNodeByName(const std::string& name) const {
    auto it = name_to_id_.find(name);
    if (it != name_to_id_.end()) {
        return it->second;
    }
    return std::nullopt;
}

bool CircuitGraph::topologicalSort(std::vector<uint32_t>& sorted_order) const {
    sorted_order.clear();
    sorted_order.reserve(nodes_.size());

    std::vector<uint32_t> in_degree(nodes_.size(), 0);
    for (const auto& node : nodes_) {
        in_degree[node.id] = static_cast<uint32_t>(node.fanin.size());
    }

    std::queue<uint32_t> q;
    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (in_degree[i] == 0) q.push(static_cast<uint32_t>(i));
    }

    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        sorted_order.push_back(u);
        for (uint32_t v : nodes_[u].fanout) {
            if (--in_degree[v] == 0) q.push(v);
        }
    }

    if (sorted_order.size() == nodes_.size()) {
        return true;
    }

    // Sequential cycle breaking at ARCH_DFF / DFF boundaries
    sorted_order.clear();
    std::fill(in_degree.begin(), in_degree.end(), 0);
    for (const auto& node : nodes_) {
        if (node.type == NodeType::ARCH_DFF || node.type == NodeType::DFF) {
            in_degree[node.id] = 0;
        } else {
            in_degree[node.id] = static_cast<uint32_t>(node.fanin.size());
        }
    }

    for (size_t i = 0; i < nodes_.size(); ++i) {
        if (in_degree[i] == 0) q.push(static_cast<uint32_t>(i));
    }

    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        sorted_order.push_back(u);
        for (uint32_t v : nodes_[u].fanout) {
            if (nodes_[v].type != NodeType::ARCH_DFF && nodes_[v].type != NodeType::DFF) {
                if (--in_degree[v] == 0) q.push(v);
            }
        }
    }

    if (sorted_order.size() < nodes_.size()) {
        std::vector<bool> visited(nodes_.size(), false);
        for (uint32_t id : sorted_order) visited[id] = true;
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (!visited[i]) sorted_order.push_back(static_cast<uint32_t>(i));
        }
    }
    return true;
}

void CircuitGraph::computeLevels() {
    std::vector<uint32_t> sorted_order;
    if (!topologicalSort(sorted_order)) return;

    for (uint32_t id : sorted_order) {
        auto& node = nodes_[id];
        if (node.type == NodeType::PI || node.type == NodeType::CONST_0 ||
            node.type == NodeType::CONST_1 || node.type == NodeType::ARCH_DFF) {
            node.level = 0;
        } else {
            uint32_t max_in = 0;
            for (uint32_t in_id : node.fanin) {
                max_in = std::max(max_in, nodes_[in_id].level);
            }
            // Clocked logic gates and balancing/buffer DFFs add 1 clock cycle;
            // SPLIT, JTL, WIRE, and PO are unclocked (0 cycles).
            if (isCombinationalGate(node.type) || node.type == NodeType::DFF || node.type == NodeType::BUF_DFF) {
                node.level = max_in + 1;
            } else {
                node.level = max_in;
            }
        }
    }
}

GraphStats CircuitGraph::computeStats(const PDKLibrary* pdk, double fclk_ghz) const {
    GraphStats st;
    st.num_pis = static_cast<uint32_t>(primary_inputs_.size());
    st.num_pos = static_cast<uint32_t>(primary_outputs_.size());

    PDKLibrary fallback;
    const PDKLibrary& lib = pdk ? *pdk : (fallback = PDKLibrary::createMITLL_SFQ5ee(), fallback);

    uint32_t clocked_cnt = 0;
    double core_static_uw = 0.0;
    double core_dyn_uw = 0.0;
    // Dynamic switching energy per fluxon flip: E_sw = I_c * Phi_0 ~ 100uA * 2.0678e-15 Wb = 2.0678e-19 J
    // At fclk_ghz with activity alpha=0.5 (data) or 1.0 (clock): P_dyn_uW = alpha * N_jjs * 100e-6 * 2.0678e-15 * fclk_ghz * 1e9 * 1e6
    const double dyn_uw_per_jj_data = 0.5 * 100e-6 * 2.067833848e-15 * (fclk_ghz * 1e9) * 1e6;
    const double dyn_uw_per_jj_clk  = 1.0 * 100e-6 * 2.067833848e-15 * (fclk_ghz * 1e9) * 1e6;

    for (const auto& node : nodes_) {
        if (node.type == NodeType::WIRE) continue;
        st.max_fanout = std::max(st.max_fanout, static_cast<uint32_t>(node.fanout.size()));
        st.logic_depth = std::max(st.logic_depth, node.level);

        const CellInfo* ci = lib.getCell(node.type);
        uint32_t jjs = node.num_jjs > 0 ? node.num_jjs : (ci ? ci->num_jjs : 0);
        double area = node.area_um2 > 0.0 ? node.area_um2 : (ci ? ci->area_um2 : 0.0);
        double p_stat = ci ? ci->power_uw : 0.0;

        if (isCombinationalGate(node.type)) {
            st.num_gates++;
            clocked_cnt++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        } else if (node.type == NodeType::SPLIT) {
            st.num_splitters++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        } else if (node.type == NodeType::DFF) {
            st.num_bal_dffs++;
            clocked_cnt++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        } else if (node.type == NodeType::BUF_DFF) {
            st.num_bal_dffs++;
            st.num_buf_dffs++;
            clocked_cnt++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        } else if (node.type == NodeType::ARCH_DFF) {
            st.num_arch_dffs++;
            clocked_cnt++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        } else if (node.type == NodeType::JTL) {
            st.num_jtls++;
            st.core_jjs += jjs;
            st.total_area_um2 += area;
            core_static_uw += p_stat;
            core_dyn_uw += jjs * dyn_uw_per_jj_data;
        }
    }

    st.total_jjs = st.core_jjs;
    const CellInfo* sp_ci = lib.getCell(NodeType::SPLIT);
    uint32_t clk_splitters = clocked_cnt > 1 ? (clocked_cnt - 1) : 0;
    st.clk_tree_jjs = clk_splitters * (sp_ci ? sp_ci->num_jjs : 4);
    double clk_static_uw = clk_splitters * (sp_ci ? sp_ci->power_uw : 1.4875);
    double clk_dyn_uw = st.clk_tree_jjs * dyn_uw_per_jj_clk;

    st.core_power_mw = (core_static_uw + core_dyn_uw) * 1e-3;
    st.clk_power_mw = (clk_static_uw + clk_dyn_uw) * 1e-3;
    st.total_power_mw = st.core_power_mw + st.clk_power_mw;
    return st;
}

bool CircuitGraph::validate(std::string& error_msg) const {
    std::vector<uint32_t> sorted;
    if (!topologicalSort(sorted)) {
        error_msg = "Topological sort failed: combinational cycle detected.";
        return false;
    }
    for (const auto& node : nodes_) {
        if (node.type == NodeType::PI || node.type == NodeType::CONST_0 ||
            node.type == NodeType::CONST_1 || node.type == NodeType::WIRE) {
            continue;
        }
        if (node.fanin.empty()) {
            error_msg = "Node " + node.name + " (id=" + std::to_string(node.id) + ") has no fanins.";
            return false;
        }
        for (uint32_t in_id : node.fanin) {
            if (in_id >= nodes_.size()) {
                error_msg = "Invalid fanin id on node " + node.name;
                return false;
            }
        }
    }
    return true;
}

std::vector<uint8_t> CircuitGraph::evaluateCombinational(const std::vector<uint8_t>& pi_bits) const {
    std::vector<uint32_t> sorted;
    topologicalSort(sorted);
    std::vector<uint8_t> val(nodes_.size(), 0);
    for (size_t i = 0; i < primary_inputs_.size() && i < pi_bits.size(); ++i) {
        val[primary_inputs_[i]] = pi_bits[i] ? 1 : 0;
    }
    for (uint32_t id : sorted) {
        const auto& n = nodes_[id];
        switch (n.type) {
            case NodeType::PI: break;
            case NodeType::CONST_0: val[id] = 0; break;
            case NodeType::CONST_1: val[id] = 1; break;
            case NodeType::WIRE:
            case NodeType::DFF:
            case NodeType::BUF_DFF:
            case NodeType::ARCH_DFF:
            case NodeType::SPLIT:
            case NodeType::JTL:
            case NodeType::PO:
                val[id] = n.fanin.empty() ? 0 : val[n.fanin[0]];
                break;
            case NodeType::NOT:
                val[id] = n.fanin.empty() ? 1 : static_cast<uint8_t>(1 - val[n.fanin[0]]);
                break;
            case NodeType::AND2:
                val[id] = (n.fanin.size() >= 2) ? static_cast<uint8_t>(val[n.fanin[0]] & val[n.fanin[1]]) : 0;
                break;
            case NodeType::OR2:
                val[id] = (n.fanin.size() >= 2) ? static_cast<uint8_t>(val[n.fanin[0]] | val[n.fanin[1]]) : 0;
                break;
            case NodeType::XOR2:
                val[id] = (n.fanin.size() >= 2) ? static_cast<uint8_t>(val[n.fanin[0]] ^ val[n.fanin[1]]) : 0;
                break;
            case NodeType::XNOR2:
                val[id] = (n.fanin.size() >= 2) ? static_cast<uint8_t>(1 - (val[n.fanin[0]] ^ val[n.fanin[1]])) : 1;
                break;
        }
    }
    std::vector<uint8_t> out(primary_outputs_.size(), 0);
    for (size_t i = 0; i < primary_outputs_.size(); ++i) {
        out[i] = val[primary_outputs_[i]];
    }
    return out;
}

CSRGraph CircuitGraph::exportCSR() const {
    CSRGraph csr;
    csr.node_types.reserve(nodes_.size());
    csr.levels.reserve(nodes_.size());
    csr.fanin_offsets.reserve(nodes_.size() + 1);
    csr.fanout_offsets.reserve(nodes_.size() + 1);

    uint32_t cur_in = 0, cur_out = 0;
    for (const auto& node : nodes_) {
        csr.node_types.push_back(static_cast<uint32_t>(node.type));
        csr.levels.push_back(node.level);
        csr.fanin_offsets.push_back(cur_in);
        for (uint32_t in_id : node.fanin) { csr.fanin_targets.push_back(in_id); cur_in++; }
        csr.fanout_offsets.push_back(cur_out);
        for (uint32_t out_id : node.fanout) { csr.fanout_targets.push_back(out_id); cur_out++; }
    }
    csr.fanin_offsets.push_back(cur_in);
    csr.fanout_offsets.push_back(cur_out);
    return csr;
}

} // namespace fluxsynth
