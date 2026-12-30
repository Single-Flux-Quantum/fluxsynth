#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include <unordered_map>
#include <vector>

namespace fluxsynth {

struct RetimingSchedule {
    std::unordered_map<uint32_t, uint32_t> L;  // Scheduled clock cycle for each node u
    std::unordered_map<uint32_t, uint32_t> M;  // Shared fanout horizon M_u >= L_u for each source u
    uint32_t target_depth{0};
    uint32_t total_shared_dffs{0};
    int64_t dual_objective{0};                 // Strong-duality certificate (must equal total_shared_dffs)
    uint32_t mcf_iterations{0};
    double solve_time_ms{0.0};
    bool strong_duality_verified{false};
};

// Native C++20 Exact Slack-Aware Shared-Chain Retiming Engine
// Solves the totally unimodular LP:
//     min  sum_{u in S} (M_u - L_u)
//     s.t. L_v - L_u >= 1      for all (u, v) in E
//          M_u - L_v >= -1     for all (u, v) in E
//          M_u - L_u >= 0      for all u in S
//          L_i = 0             for all i in launch_nodes
//          L_o <= D <= M_o     for all o in po_drivers (combinational PO alignment)
// via Primal-Dual Successive Shortest Path Min-Cost Flow with Dinic zero-reduced-cost
// blocking flow warm-start, binary-heap Dijkstra, and SPFA integer potential recovery.
// Zero external LP/ILP solver dependency; provably 0.000% gap vs HiGHS LP/ILP.
class ExactFlowRetimer {
public:
    static RetimingSchedule solveASAP(const CircuitGraph& graph, bool align_pos = true);
    static RetimingSchedule solveExactMinCostFlow(const CircuitGraph& graph, bool align_pos = true);
};

} // namespace fluxsynth
