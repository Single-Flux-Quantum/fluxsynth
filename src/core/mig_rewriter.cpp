#include "fluxsynth/mig_rewriter.hpp"
#include <algorithm>
#include <iostream>

namespace fluxsynth {

bool MigRewriter::rewriteAndSchedule(CircuitGraph& graph, MigStats* stats) {
    if (stats) {
        *stats = MigStats{};
    }

    std::vector<uint32_t> top_order;
    if (!graph.topologicalSort(top_order)) {
        return false;
    }

    // Ensure CONST_0 and CONST_1 nodes exist in graph
    uint32_t c0_id = 0;
    uint32_t c1_id = 0;
    bool found_c0 = false;
    bool found_c1 = false;

    for (uint32_t id : top_order) {
        if (graph.getNode(id).type == NodeType::CONST_0) {
            c0_id = id;
            found_c0 = true;
        } else if (graph.getNode(id).type == NodeType::CONST_1) {
            c1_id = id;
            found_c1 = true;
        }
    }

    if (!found_c0) {
        c0_id = graph.addNode(NodeType::CONST_0, "const_0_mig");
    }
    if (!found_c1) {
        c1_id = graph.addNode(NodeType::CONST_1, "const_1_mig");
    }

    const CellInfo* maj_cell = pdk_.getCell(NodeType::MAJ3);
    double maj_area = maj_cell ? maj_cell->area_um2 : 2100.0;
    double maj_delay = maj_cell ? maj_cell->delay_ps : 9.0;
    uint32_t maj_jjs = maj_cell ? maj_cell->num_jjs : 8;
    std::string maj_name = maj_cell ? maj_cell->name : "MAJ3T";

    uint32_t maj_count = 0;
    uint32_t not_absorbed = 0;

    // 1. Transform gates to Majority-3 gates
    for (uint32_t node_id : top_order) {
        auto& node = graph.getNode(node_id);

        if (node.type == NodeType::AND2) {
            node.type = NodeType::MAJ3;
            node.mapped_cell = maj_name;
            node.area_um2 = maj_area;
            node.delay_ps = maj_delay;
            node.num_jjs = maj_jjs;
            graph.addEdge(c0_id, node_id);
            maj_count++;
        } else if (node.type == NodeType::OR2) {
            node.type = NodeType::MAJ3;
            node.mapped_cell = maj_name;
            node.area_um2 = maj_area;
            node.delay_ps = maj_delay;
            node.num_jjs = maj_jjs;
            graph.addEdge(c1_id, node_id);
            maj_count++;
        }
    }

    // 2. Inverter absorption pass (zero-cost reverse polarity)
    if (config_.absorb_inverters) {
        for (uint32_t node_id : top_order) {
            auto& node = graph.getNode(node_id);
            if (node.type != NodeType::MAJ3) continue;

            for (size_t i = 0; i < node.fanin.size(); ++i) {
                uint32_t src_id = node.fanin[i];
                const auto& src_node = graph.getNode(src_id);
                if (src_node.type == NodeType::NOT && src_node.fanin.size() == 1) {
                    uint32_t grand_src = src_node.fanin[0];
                    graph.removeEdge(src_id, node_id);
                    graph.addEdge(grand_src, node_id);
                    node.flags |= (1 << i); // Mark input i as inverted phase
                    not_absorbed++;
                }
            }
        }
    }

    // 3. Compute topological levels and 4-phase AC clock schedule
    graph.computeLevels();

    if (config_.enable_aqfp_4phase) {
        for (uint32_t node_id : top_order) {
            const auto& node = graph.getNode(node_id);
            uint32_t phase = node.level % 4;
            if (stats) {
                stats->phase_assignments[phase]++;
            }
        }
    }

    if (stats) {
        stats->maj3_nodes_created = maj_count;
        stats->inverters_absorbed = not_absorbed;
        stats->max_phase_latency = graph.getMaxLevel();
        stats->total_area_um2 = maj_count * maj_area;
        stats->total_jjs = maj_count * maj_jjs;
    }

    return true;
}

} // namespace fluxsynth
