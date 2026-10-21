#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <cstdint>

namespace fluxsynth {

struct DSFQStats {
    uint32_t jtls_inserted{0};
    uint32_t paths_audited{0};
    uint32_t skews_within_tolerance{0};
    uint32_t skews_mitigated{0};
    double max_unmitigated_skew_ps{0.0};
    double max_remaining_skew_ps{0.0};
};

struct DSFQConfig {
    double retention_time_ps{15.0};    // Gate input skew tolerance window (tau_retention)
    double jtl_unit_delay_ps{5.0};     // Single JTL delay element latency
    double jtl_area_um2{350.0};        // Compact JTL footprint
    uint32_t jtl_jjs{2};               // JJs per JTL buffer
    bool verbose{false};
};

class DSFQWaveBalancer {
public:
    explicit DSFQWaveBalancer(const PDKLibrary& pdk, DSFQConfig config = DSFQConfig{})
        : pdk_(pdk), config_(config) {}

    // Run wave-pipelined delay balancing for asynchronous DSFQ circuits
    bool balance(CircuitGraph& graph, DSFQStats* stats = nullptr);

private:
    [[maybe_unused]] const PDKLibrary& pdk_;
    DSFQConfig config_;

    void insertJTLChain(CircuitGraph& graph, uint32_t src_id, uint32_t dst_id, uint32_t num_jtls);
};

} // namespace fluxsynth
