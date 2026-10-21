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
    
    nodes_.push_back(node);
    name_to_id_[node.name] = id;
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

    auto& src = nodes_[src_id];
    auto& dst = nodes_[dst_id];

    if (std::find(src.fanout.begin(), src.fanout.end(), dst_id) == src.fanout.end()) {
        src.fanout.push_back(dst_id);
    }
    if (std::find(dst.fanin.begin(), dst.fanin.end(), src_id) == dst.fanin.end()) {
        dst.fanin.push_back(src_id);
    }
}

void CircuitGraph::removeEdge(uint32_t src_id, uint32_t dst_id) {
    if (src_id >= nodes_.size() || dst_id >= nodes_.size()) return;

    auto& src = nodes_[src_id];
    auto& dst = nodes_[dst_id];

    src.fanout.erase(std::remove(src.fanout.begin(), src.fanout.end(), dst_id), src.fanout.end());
    dst.fanin.erase(std::remove(dst.fanin.begin(), dst.fanin.end(), src_id), dst.fanin.end());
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
        if (in_degree[i] == 0) {
            q.push(static_cast<uint32_t>(i));
        }
    }

    while (!q.empty()) {
        uint32_t u = q.front();
        q.pop();
        sorted_order.push_back(u);

        for (uint32_t v : nodes_[u].fanout) {
            if (--in_degree[v] == 0) {
                q.push(v);
            }
        }
    }

    return sorted_order.size() == nodes_.size();
}

void CircuitGraph::computeLevels() {
    std::vector<uint32_t> sorted_order;
    if (!topologicalSort(sorted_order)) {
        return; // Cycle detected
    }

    for (uint32_t id : sorted_order) {
        auto& node = nodes_[id];
        if (node.type == NodeType::PI || node.type == NodeType::CONST_0 || node.type == NodeType::CONST_1) {
            node.level = 0;
        } else {
            uint32_t max_in_level = 0;
            for (uint32_t in_id : node.fanin) {
                max_in_level = std::max(max_in_level, nodes_[in_id].level);
            }
            // In SFQ Gate-Level Pipelining, clocked logic gates and DFFs increment level by 1
            if (node.type == NodeType::AND2 || node.type == NodeType::OR2 ||
                node.type == NodeType::XOR2 || node.type == NodeType::NOT ||
                node.type == NodeType::DFF || node.type == NodeType::MAJ3) {
                node.level = max_in_level + 1;
            } else {
                // Splitters and wires are unclocked / continuous
                node.level = max_in_level;
            }
        }
    }
}

GraphStats CircuitGraph::computeStats() const {
    GraphStats stats;
    stats.num_pis = static_cast<uint32_t>(primary_inputs_.size());
    stats.num_pos = static_cast<uint32_t>(primary_outputs_.size());

    for (const auto& node : nodes_) {
        stats.max_fanout = std::max(stats.max_fanout, static_cast<uint32_t>(node.fanout.size()));
        stats.logic_depth = std::max(stats.logic_depth, node.level);
        stats.total_jjs += node.num_jjs;
        stats.total_area_um2 += node.area_um2;

        if (node.type == NodeType::AND2 || node.type == NodeType::OR2 ||
            node.type == NodeType::XOR2 || node.type == NodeType::NOT ||
            node.type == NodeType::MAJ3) {
            stats.num_gates++;
        } else if (node.type == NodeType::SPLIT) {
            stats.num_splitters++;
        } else if (node.type == NodeType::DFF) {
            stats.num_dffs++;
        }
    }

    return stats;
}

bool CircuitGraph::validate(std::string& error_msg) const {
    std::vector<uint32_t> sorted;
    if (!topologicalSort(sorted)) {
        error_msg = "Topological sort failed: combinational cycle detected in graph!";
        return false;
    }

    for (const auto& node : nodes_) {
        if (node.type != NodeType::PI && node.type != NodeType::CONST_0 && node.type != NodeType::CONST_1) {
            if (node.fanin.empty()) {
                error_msg = "Node " + node.name + " (id=" + std::to_string(node.id) + ") has no inputs!";
                return false;
            }
        }
        for (uint32_t in_id : node.fanin) {
            if (in_id >= nodes_.size()) {
                error_msg = "Node " + node.name + " references invalid fanin id " + std::to_string(in_id);
                return false;
            }
        }
    }

    return true;
}

CSRGraph CircuitGraph::exportCSR() const {
    CSRGraph csr;
    csr.node_types.reserve(nodes_.size());
    csr.levels.reserve(nodes_.size());
    csr.fanin_offsets.reserve(nodes_.size() + 1);
    csr.fanout_offsets.reserve(nodes_.size() + 1);

    uint32_t cur_in = 0;
    uint32_t cur_out = 0;

    for (const auto& node : nodes_) {
        csr.node_types.push_back(static_cast<uint32_t>(node.type));
        csr.levels.push_back(node.level);

        csr.fanin_offsets.push_back(cur_in);
        for (uint32_t in_id : node.fanin) {
            csr.fanin_targets.push_back(in_id);
            cur_in++;
        }

        csr.fanout_offsets.push_back(cur_out);
        for (uint32_t out_id : node.fanout) {
            csr.fanout_targets.push_back(out_id);
            cur_out++;
        }
    }

    csr.fanin_offsets.push_back(cur_in);
    csr.fanout_offsets.push_back(cur_out);
    return csr;
}

} // namespace fluxsynth
