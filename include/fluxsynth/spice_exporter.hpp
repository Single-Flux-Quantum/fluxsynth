#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <string>

namespace fluxsynth {

struct SpiceExportOptions {
    double clock_period_ps{20.0};  // 50 GHz
    double sim_duration_ps{500.0};
    bool include_testbench{true};
};

class SpiceExporter {
public:
    explicit SpiceExporter(const PDKLibrary& pdk) : pdk_(pdk) {}

    bool exportFile(const CircuitGraph& graph, const std::string& filepath, const SpiceExportOptions& options = {});
    std::string exportString(const CircuitGraph& graph, const SpiceExportOptions& options = {});

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
