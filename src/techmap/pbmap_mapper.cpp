#include "fluxsynth/pbmap_mapper.hpp"
#include <algorithm>
#include <iostream>
#include <queue>

namespace fluxsynth {

bool PBMapEngine::mapAndBalance(CircuitGraph& graph, PBMapStats* stats) {
    if (stats) {
        *stats = PBMapStats{};
    }

    std::vector<uint32_t> top_order;
    if (!graph.topologicalSort(top_order)) {
        std::cerr << "[PBMap] Error: Circuit graph contains combinational cycles.\n";
        return false;
    }

    graph.computeLevels();

    std::unordered_map<uint32_t, std::vector<Cut>> all_cuts;
    std::unordered_map<uint32_t, Cut> best_cut_map;
    // 1. Enumerate cuts and select best cut via dynamic programming
    for (uint32_t node_id : top_order) {
        const auto& node = graph.getNode(node_id);

        if (node.type == NodeType::PI || node.type == NodeType::CONST_0 || node.type == NodeType::CONST_1) {
            Cut trivial;
            trivial.leaves = {node_id};
            trivial.matched_type = node.type;
            trivial.level = 0;
            trivial.area = 0.0;
            trivial.cost = 0.0;
            trivial.skew_dffs = 0;
            all_cuts[node_id].push_back(trivial);
            best_cut_map[node_id] = trivial;
            continue;
        }

        // Trivial cut
        Cut trivial;
        trivial.leaves = {node_id};
        trivial.matched_type = node.type;
        trivial.level = node.level;
        trivial.cost = 1e9;
        all_cuts[node_id].push_back(trivial);

        // Immediate fanin cut
        std::vector<uint32_t> imm_leaves = node.fanin;
        std::sort(imm_leaves.begin(), imm_leaves.end());
        imm_leaves.erase(std::unique(imm_leaves.begin(), imm_leaves.end()), imm_leaves.end());

        Cut best_cut = evaluateCut(graph, node_id, imm_leaves, best_cut_map);
        all_cuts[node_id].push_back(best_cut);

        // K-feasible cut combination across fanins
        if (node.fanin.size() == 2) {
            uint32_t u1 = node.fanin[0];
            uint32_t u2 = node.fanin[1];

            const auto& cuts1 = all_cuts[u1];
            const auto& cuts2 = all_cuts[u2];

            for (const auto& c1 : cuts1) {
                for (const auto& c2 : cuts2) {
                    std::vector<uint32_t> merged = c1.leaves;
                    for (uint32_t leaf : c2.leaves) {
                        if (std::find(merged.begin(), merged.end(), leaf) == merged.end()) {
                            merged.push_back(leaf);
                        }
                    }

                    if (merged.size() <= config_.max_cut_size && !merged.empty()) {
                        std::sort(merged.begin(), merged.end());
                        Cut candidate = evaluateCut(graph, node_id, merged, best_cut_map);
                        all_cuts[node_id].push_back(candidate);
                        if (candidate.cost < best_cut.cost) {
                            best_cut = candidate;
                        }
                    }
                }
            }
        }

        best_cut_map[node_id] = best_cut;
        if (stats) {
            stats->total_cuts_enumerated += static_cast<uint32_t>(all_cuts[node_id].size());
        }
    }

    // 2. Perform graph covering and path-balancing insertion
    coverAndBalance(graph, top_order, best_cut_map, stats);

    return true;
}

Cut PBMapEngine::evaluateCut(const CircuitGraph& graph,
                            uint32_t node_id,
                            const std::vector<uint32_t>& leaf_set,
                            const std::unordered_map<uint32_t, Cut>& best_cut_map) {
    Cut c;
    c.leaves = leaf_set;
    const auto& node = graph.getNode(node_id);
    c.matched_type = node.type;

    const CellInfo* cell = pdk_.getCell(node.type);
    c.cell_name = cell ? cell->name : nodeTypeToString(node.type);
    c.area = cell ? cell->area_um2 : 1400.0;

    const CellInfo* dff_cell = pdk_.getCell(NodeType::DFF);
    double dff_area = dff_cell ? dff_cell->area_um2 : 1400.0;

    uint32_t max_leaf_level = 0;
    double leaf_cost_sum = 0.0;

    for (uint32_t leaf : leaf_set) {
        auto it = best_cut_map.find(leaf);
        if (it != best_cut_map.end()) {
            max_leaf_level = std::max(max_leaf_level, it->second.level);
            leaf_cost_sum += it->second.cost;
        } else {
            max_leaf_level = std::max(max_leaf_level, graph.getNode(leaf).level);
        }
    }

    c.level = max_leaf_level + 1;

    // Calculate balancing skew penalty
    uint32_t skew_dffs = 0;
    for (uint32_t leaf : leaf_set) {
        uint32_t l_level = graph.getNode(leaf).level;
        auto it = best_cut_map.find(leaf);
        if (it != best_cut_map.end()) {
            l_level = it->second.level;
        }
        if (l_level < max_leaf_level) {
            skew_dffs += (max_leaf_level - l_level);
        }
    }

    c.skew_dffs = skew_dffs;
    c.cost = c.area + leaf_cost_sum + config_.lambda_balancing * skew_dffs * dff_area;

    return c;
}

void PBMapEngine::coverAndBalance(CircuitGraph& graph,
                                  const std::vector<uint32_t>& top_order,
                                  const std::unordered_map<uint32_t, Cut>& best_cut_map,
                                  PBMapStats* stats) {
    const CellInfo* dff_cell = pdk_.getCell(NodeType::DFF);
    double delay = dff_cell ? dff_cell->delay_ps : 7.5;
    double area = dff_cell ? dff_cell->area_um2 : 1400.0;
    uint32_t jjs = dff_cell ? dff_cell->num_jjs : 4;
    std::string cell_name = dff_cell ? dff_cell->name : "DFFT";

    // Set of nodes actively chosen in the cover
    std::set<uint32_t> required_nodes;
    for (uint32_t po : graph.getPrimaryOutputs()) {
        required_nodes.insert(po);
    }

    // Traverse in reverse topological order to propagate required nodes
    for (auto it = top_order.rbegin(); it != top_order.rend(); ++it) {
        uint32_t v = *it;
        if (required_nodes.find(v) == required_nodes.end()) continue;

        auto cut_it = best_cut_map.find(v);
        if (cut_it != best_cut_map.end()) {
            for (uint32_t leaf : cut_it->second.leaves) {
                required_nodes.insert(leaf);
            }
        }
    }

    // Balance required multi-input nodes
    uint32_t total_dffs = 0;
    for (uint32_t dst_id : top_order) {
        if (required_nodes.find(dst_id) == required_nodes.end()) continue;

        auto& node = graph.getNode(dst_id);
        if (node.fanin.size() <= 1) continue;

        uint32_t max_in_level = 0;
        for (uint32_t in_id : node.fanin) {
            max_in_level = std::max(max_in_level, graph.getNode(in_id).level);
        }

        std::vector<uint32_t> current_fanin = node.fanin;
        for (uint32_t src_id : current_fanin) {
            uint32_t src_level = graph.getNode(src_id).level;
            if (src_level < max_in_level) {
                uint32_t num_dffs = max_in_level - src_level;
                total_dffs += num_dffs;

                graph.removeEdge(src_id, dst_id);
                uint32_t prev_id = src_id;
                uint32_t cur_level = src_level;

                for (uint32_t k = 0; k < num_dffs; ++k) {
                    uint32_t dff_id = graph.addNode(NodeType::DFF, "pbmap_dff_" + std::to_string(src_id) + "_to_" + std::to_string(dst_id) + "_" + std::to_string(k));
                    auto& d_node = graph.getNode(dff_id);
                    d_node.mapped_cell = cell_name;
                    d_node.delay_ps = delay;
                    d_node.area_um2 = area;
                    d_node.num_jjs = jjs;
                    d_node.level = cur_level + 1;
                    cur_level++;

                    graph.addEdge(prev_id, dff_id);
                    prev_id = dff_id;
                }
                graph.addEdge(prev_id, dst_id);
            }
        }
    }

    graph.computeLevels();

    if (stats) {
        stats->mapped_cells = static_cast<uint32_t>(required_nodes.size());
        stats->dffs_inserted = total_dffs;
        stats->max_depth = graph.getMaxLevel();
    }
}

} // namespace fluxsynth
