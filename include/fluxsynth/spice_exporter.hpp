#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <string>
#include <vector>

namespace fluxsynth {

struct SpiceExportOptions {
    double clock_period_ps{50.0};    // Default 20.0 GHz (T_clk = 50 ps)
    uint32_t warmup_cycles{2};
    uint32_t flush_extra_cycles{4};
    bool include_probe_subckt{true}; // Uses JTLT_PROBE + 2.0 Ohm matched PTL load
    std::string cell_inc_path{"mitll_sfq5ee_cells.inc"};
    uint32_t num_auto_vectors{4};    // Auto-generated vectors when test_vectors is empty (exhaustive if 2^n <= N)
    // Optional explicit multi-vector PI stimuli: vectors[vec_idx][pi_idx] in {0, 1}.
    std::vector<std::vector<uint8_t>> test_vectors;
};

// Emits physically valid ColdFlux RSFQlib v2.1 PTL JoSIM SPICE testbenches:
//   - Dedicated 2.0 Ohm + JTLT clock shapers per clocked cell
//   - Dedicated 2.0 Ohm + JTLT primary-input pulse shapers
//   - Exact dedicated Q1/Q2 splitter net wiring (zero output shorts)
//   - Matched 2.0 Ohm + JTLT_PROBE output monitors with .print NODEV probes
class SpiceExporter {
public:
    explicit SpiceExporter(const PDKLibrary& pdk) : pdk_(pdk) {}

    static std::vector<std::vector<uint8_t>> generateTestVectors(size_t n_pi, uint32_t n_vecs);

    bool exportFile(const CircuitGraph& graph,
                    const std::string& filepath,
                    const SpiceExportOptions& options = {}) const;

    std::string exportString(const CircuitGraph& graph,
                             const SpiceExportOptions& options = {}) const;

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
