#include "fluxsynth/path_balancer.hpp"
#include <algorithm>
#include <vector>

namespace fluxsynth {

bool PathBalancer::balance(CircuitGraph& graph, BalancerStats* stats) {
    if (stats) {
        *stats = BalancerStats{};
    }

    const CellInfo* dff_cell = pdk_.getCell(NodeType::DFF);
    double delay = dff_cell ? dff_cell->delay_ps : 7.5;
    double area = dff_cell ? dff_cell->area_um2 : 1400.0;
    uint32_t jjs = dff_cell ? dff_cell->num_jjs : 4;
    std::string cell_name = dff_cell ? dff_cell->name : "DFFT";

    // 1. Initial levelization
    graph.computeLevels();

    std::vector<uint32_t> sorted_order;
    if (!graph.topologicalSort(sorted_order)) {
        return false;
    }

    // 2. Iterate nodes in topological order and balance converging inputs
    for (uint32_t dst_id : sorted_order) {
        const auto& node = graph.getNode(dst_id);

        // Only multi-input clocked gates need strict input level equalization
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
                insertDFFChain(graph, src_id, dst_id, num_dffs);

                if (stats) {
                    stats->dffs_inserted += num_dffs;
                    stats->balanced_paths++;
                    stats->max_slack_resolved = std::max(stats->max_slack_resolved, num_dffs);
                }
            }
        }
    }

    // Final level recalculation
    graph.computeLevels();
    return true;
}

void PathBalancer::insertDFFChain(CircuitGraph& graph, uint32_t src_id, uint32_t dst_id, uint32_t num_dffs) {
    if (num_dffs == 0) return;

    const CellInfo* dff_cell = pdk_.getCell(NodeType::DFF);
    double delay = dff_cell ? dff_cell->delay_ps : 7.5;
    double area = dff_cell ? dff_cell->area_um2 : 1400.0;
    uint32_t jjs = dff_cell ? dff_cell->num_jjs : 4;
    std::string cell_name = dff_cell ? dff_cell->name : "DFFT";

    graph.removeEdge(src_id, dst_id);

    uint32_t prev_id = src_id;
    uint32_t cur_level = graph.getNode(src_id).level;

    for (uint32_t k = 0; k < num_dffs; ++k) {
        uint32_t dff_id = graph.addNode(NodeType::DFF, "bal_dff_" + std::to_string(src_id) + "_to_" + std::to_string(dst_id) + "_" + std::to_string(k));
        auto& dff_node = graph.getNode(dff_id);
        dff_node.mapped_cell = cell_name;
        dff_node.delay_ps = delay;
        dff_node.area_um2 = area;
        dff_node.num_jjs = jjs;
        dff_node.level = cur_level + 1;
        cur_level++;

        graph.addEdge(prev_id, dff_id);
        prev_id = dff_id;
    }

    graph.addEdge(prev_id, dst_id);
}

} // namespace fluxsynth
