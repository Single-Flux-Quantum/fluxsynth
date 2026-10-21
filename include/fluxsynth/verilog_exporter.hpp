#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <string>

namespace fluxsynth {

class VerilogExporter {
public:
    explicit VerilogExporter(const PDKLibrary& pdk) : pdk_(pdk) {}

    bool exportFile(const CircuitGraph& graph, const std::string& filepath);
    std::string exportString(const CircuitGraph& graph);

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
