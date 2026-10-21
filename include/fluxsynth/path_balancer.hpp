#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"

namespace fluxsynth {

struct BalancerStats {
    uint32_t dffs_inserted{0};
    uint32_t balanced_paths{0};
    uint32_t max_slack_resolved{0};
};

class PathBalancer {
public:
    explicit PathBalancer(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Balance all converging paths by inserting synchronization DFF buffers
    bool balance(CircuitGraph& graph, BalancerStats* stats = nullptr);

private:
    const PDKLibrary& pdk_;

    void insertDFFChain(CircuitGraph& graph, uint32_t src_id, uint32_t dst_id, uint32_t num_dffs);
};

} // namespace fluxsynth
