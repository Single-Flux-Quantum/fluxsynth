#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <cstdint>

namespace fluxsynth {

struct MigStats {
    uint32_t maj3_nodes_created{0};
    uint32_t inverters_absorbed{0};
    uint32_t phase_assignments[4]{0, 0, 0, 0}; // Count of gates in Phase 0, 1, 2, 3
    uint32_t max_phase_latency{0};
    double total_area_um2{0.0};
    uint32_t total_jjs{0};
};

struct MigConfig {
    bool enable_aqfp_4phase{true};     // Assign 4-phase AC clock excitation (0, 90, 180, 270 deg)
    bool absorb_inverters{true};       // Zero-cost polarity negation in AQFP/SFQ
};

class MigRewriter {
public:
    explicit MigRewriter(const PDKLibrary& pdk, MigConfig config = MigConfig{})
        : pdk_(pdk), config_(config) {}

    // Rewrite circuit graph to native Majority-Inverter Graph and schedule 4-phase AC clocking
    bool rewriteAndSchedule(CircuitGraph& graph, MigStats* stats = nullptr);

private:
    const PDKLibrary& pdk_;
    MigConfig config_;
};

} // namespace fluxsynth
