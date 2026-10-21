#include "fluxsynth/dsfq_balancer.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <iostream>

namespace fluxsynth {

bool DSFQWaveBalancer::balance(CircuitGraph& graph, DSFQStats* stats) {
    if (stats) {
        *stats = DSFQStats{};
    }

    std::vector<uint32_t> top_order;
    if (!graph.topologicalSort(top_order)) {
        return false;
    }

    // 1. Calculate physical propagation arrival times (picoseconds) for each node
    std::unordered_map<uint32_t, double> arrival_times;

    for (uint32_t node_id : top_order) {
        const auto& node = graph.getNode(node_id);
        if (node.fanin.empty()) {
            arrival_times[node_id] = 0.0;
            continue;
        }

        double max_arr = 0.0;
        for (uint32_t in_id : node.fanin) {
            max_arr = std::max(max_arr, arrival_times[in_id]);
        }
        arrival_times[node_id] = max_arr + node.delay_ps;
    }

    // 2. Audit input skews at multi-input gates and insert JTLs only when skew > tau_retention
    for (uint32_t dst_id : top_order) {
        const auto& node = graph.getNode(dst_id);
        if (node.fanin.size() <= 1) continue;

        double max_arr = 0.0;
        double min_arr = 1e12;

        for (uint32_t in_id : node.fanin) {
            double arr = arrival_times[in_id];
            max_arr = std::max(max_arr, arr);
            min_arr = std::min(min_arr, arr);
        }

        double skew = max_arr - min_arr;
        if (stats) {
            stats->paths_audited++;
            stats->max_unmitigated_skew_ps = std::max(stats->max_unmitigated_skew_ps, skew);
        }

        if (skew <= config_.retention_time_ps) {
            // Signal arrives within gate retention time window! No buffer needed!
            if (stats) stats->skews_within_tolerance++;
            continue;
        }

        // Skew exceeds retention time -> insert minimal JTLs on earlier paths
        std::vector<uint32_t> current_fanin = node.fanin;
        for (uint32_t src_id : current_fanin) {
            double src_arr = arrival_times[src_id];
            double path_skew = max_arr - src_arr;

            if (path_skew > config_.retention_time_ps) {
                double excess_skew = path_skew - (config_.retention_time_ps * 0.8); // 20% margin
                uint32_t num_jtls = static_cast<uint32_t>(std::ceil(excess_skew / config_.jtl_unit_delay_ps));

                if (num_jtls > 0) {
                    insertJTLChain(graph, src_id, dst_id, num_jtls);
                    arrival_times[src_id] += num_jtls * config_.jtl_unit_delay_ps;

                    if (stats) {
                        stats->jtls_inserted += num_jtls;
                        stats->skews_mitigated++;
                    }
                }
            }
        }
    }

    graph.computeLevels();
    return true;
}

void DSFQWaveBalancer::insertJTLChain(CircuitGraph& graph, uint32_t src_id, uint32_t dst_id, uint32_t num_jtls) {
    if (num_jtls == 0) return;

    graph.removeEdge(src_id, dst_id);
    uint32_t prev_id = src_id;

    for (uint32_t k = 0; k < num_jtls; ++k) {
        uint32_t jtl_id = graph.addNode(NodeType::JTL, "dsfq_jtl_" + std::to_string(src_id) + "_to_" + std::to_string(dst_id) + "_" + std::to_string(k));
        auto& jtl_node = graph.getNode(jtl_id);
        jtl_node.mapped_cell = "JTL";
        jtl_node.delay_ps = config_.jtl_unit_delay_ps;
        jtl_node.area_um2 = config_.jtl_area_um2;
        jtl_node.num_jjs = config_.jtl_jjs;

        graph.addEdge(prev_id, jtl_id);
        prev_id = jtl_id;
    }

    graph.addEdge(prev_id, dst_id);
}

} // namespace fluxsynth
