#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"

namespace fluxsynth {

class TechMapper {
public:
    explicit TechMapper(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Map logical nodes in the graph to physical PDK cells
    bool map(CircuitGraph& graph);

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
