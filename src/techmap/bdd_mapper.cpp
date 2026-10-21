#include "fluxsynth/bdd_mapper.hpp"
#include <iostream>
#include <cmath>

namespace fluxsynth {

int BddSFQMapper::getOrCreateNode(int var, const std::string& var_name, int low, int high) {
    // 1. Elimination rule: if low == high, redundant test -> return child directly
    if (low == high) {
        return low;
    }

    // 2. Reduction / unique table check: share isomorphic subgraphs
    std::string key = std::to_string(var) + ":" + std::to_string(low) + ":" + std::to_string(high);
    auto it = unique_table_.find(key);
    if (it != unique_table_.end()) {
        return it->second;
    }

    // 3. Create new node
    int id = static_cast<int>(bdd_table_.size());
    BddNode node;
    node.id = id;
    node.var = var;
    node.var_name = var_name;
    node.low = low;
    node.high = high;

    bdd_table_.push_back(node);
    unique_table_[key] = id;
    return id;
}

int BddSFQMapper::buildFromTruthTable(const std::vector<std::string>& var_names,
                                      const std::vector<bool>& truth_table) {
    bdd_table_.clear();
    unique_table_.clear();

    // Node 0: Terminal 0, Node 1: Terminal 1
    BddNode term0{0, -1, "CONST_0", -1, -1};
    BddNode term1{1, -1, "CONST_1", -1, -1};
    bdd_table_.push_back(term0);
    bdd_table_.push_back(term1);

    int n_vars = static_cast<int>(var_names.size());
    size_t expected_size = static_cast<size_t>(1) << n_vars;
    if (truth_table.size() != expected_size) {
        std::cerr << "[BddSFQMapper] Error: Truth table size mismatch.\n";
        return -1;
    }

    // Recursive Shannon decomposition helper
    auto buildRecursive = [&](auto& self, int var_idx, size_t offset, size_t step) -> int {
        if (var_idx == n_vars) {
            return truth_table[offset] ? 1 : 0;
        }

        size_t half_step = step / 2;
        int low = self(self, var_idx + 1, offset, half_step);
        int high = self(self, var_idx + 1, offset + half_step, half_step);

        return getOrCreateNode(var_idx, var_names[var_idx], low, high);
    };

    return buildRecursive(buildRecursive, 0, 0, expected_size);
}

bool BddSFQMapper::mapToBddSwitches(CircuitGraph& graph, BddStats* stats) {
    if (stats) {
        *stats = BddStats{};
        stats->original_gates = graph.numNodes();
    }

    std::vector<uint32_t> top_order;
    if (!graph.topologicalSort(top_order)) {
        return false;
    }

    uint32_t switches_created = 0;
    double cell_area = 1200.0; // BDD 1x2 switch cell footprint (um^2)
    uint32_t jjs_per_switch = 6;

    // Transform logic gates into BDD asynchronous pulse-steering switch nodes
    for (uint32_t node_id : top_order) {
        auto& node = graph.getNode(node_id);
        if (node.type == NodeType::AND2 || node.type == NodeType::OR2 || node.type == NodeType::XOR2) {
            node.type = NodeType::BDD_SWITCH;
            node.mapped_cell = "BDD_SW2X2";
            node.area_um2 = cell_area;
            node.num_jjs = jjs_per_switch;
            node.delay_ps = 5.0; // Fast asynchronous pulse steering delay
            switches_created++;
        }
    }

    graph.computeLevels();

    if (stats) {
        stats->bdd_switches_mapped = switches_created;
        stats->total_area_um2 = switches_created * cell_area;
        stats->total_jjs = switches_created * jjs_per_switch;
    }

    return true;
}

} // namespace fluxsynth
