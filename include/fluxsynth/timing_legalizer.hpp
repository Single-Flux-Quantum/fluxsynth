#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include "fluxsynth/exact_retimer.hpp"
#include <string>

namespace fluxsynth {

enum class LegalizationMode : uint8_t {
    GLP_ASAP = 0,       // ColdFlux baseline: ASAP + balanced binary splitters + unshared edge DFFs
    LIN_SPLIT_ASAP,     // Aviles ISVLSI 2024: ASAP + tapped linear-pipeline shared DFF chains
    EXACT_FLOW,         // Native C++20 Exact Dual Min-Cost Flow Retiming + tapped linear splitters
    DUAL_LEGAL          // FluxSynth v2.0 Full: Exact Flow + F_cap setup capping + JTLT hold buffering
};

struct LegalizationConfig {
    LegalizationMode mode{LegalizationMode::DUAL_LEGAL};
    uint32_t fanout_cap{4};          // F_cap = 4 => h_split <= 2 (<= 18.8 ps unclocked splitter delay)
    uint32_t max_cap_iters{12};
    bool enable_hold_fix{true};      // Insert 1x unclocked JTLT on h_split=0 fast->NOTT hold races
    bool align_pos{true};            // Align all pure-combinational POs to identical D_max cycle
    double target_fclk_ghz{20.0};    // Reference clock frequency for power/STA audit
};

struct LegalizationReport {
    LegalizationMode mode{LegalizationMode::DUAL_LEGAL};
    uint32_t depth_cycles{0};
    uint32_t logic_gates{0};
    uint32_t splitters{0};
    uint32_t bal_dffs{0};
    uint32_t buf_dffs{0};
    uint32_t arch_dffs{0};
    uint32_t jtl_hold_buffers{0};
    uint32_t setup_cap_iters{0};
    uint32_t max_local_fanout{0};
    uint32_t max_splitter_depth{0};
    uint32_t hold_violations_fixed{0};
    uint32_t remaining_hold_violations{0};
    double worst_setup_path_ps{0.0};
    double predicted_fmax_ghz{0.0};
    double worst_hold_slack_ps{0.0};
    bool strong_duality_verified{false};
    bool combinational_equiv_verified{false};
    double retimer_ms{0.0};
    double total_ms{0.0};
    GraphStats stats;
};

// FluxSynth v2.0 Dual-Constraint Physical Timing Legalizer & Splitter Synthesizer
class PhysicalLegalizer {
public:
    explicit PhysicalLegalizer(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Takes an unlegalized combinational/sequential DAG `input_dag`, produces a fully
    // mapped, cycle-balanced, fanout-legalized SFQ `output_graph`, and populates `report`.
    bool legalize(const CircuitGraph& input_dag,
                  CircuitGraph& output_graph,
                  const LegalizationConfig& cfg,
                  LegalizationReport* report = nullptr) const;

    // Fast multi-vector Boolean equivalence check (64 deterministic + corner vectors)
    static bool verifyCombinationalEquivalence(const CircuitGraph& orig_dag,
                                               const CircuitGraph& legalized_graph,
                                               uint32_t num_vectors = 64);

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
