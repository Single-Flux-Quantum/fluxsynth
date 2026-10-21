#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"

namespace fluxsynth {

class SplitterSynthesizer {
public:
    explicit SplitterSynthesizer(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Enforce Fan-out = 1 physical rule by inserting balanced active binary splitter trees
    bool synthesize(CircuitGraph& graph);

private:
    const PDKLibrary& pdk_;

    void insertBinarySplitterTree(CircuitGraph& graph, uint32_t src_id, const std::vector<uint32_t>& targets);
};

} // namespace fluxsynth
