#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <string>

namespace fluxsynth {

class VerilogExporter {
public:
    explicit VerilogExporter(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Structural SFQ gate-level Verilog (instantiating AND2T, OR2T, XORT, XNORT, NOTT, DFFT, SPLIT, JTLT)
    bool exportFile(const CircuitGraph& graph, const std::string& filepath) const;
    std::string exportString(const CircuitGraph& graph) const;

    // Formal Combinational Equivalence Checking (CEC) Verilog where DFFT/BUF_DFF/SPLIT/JTLT
    // are modeled as transparent wires so `yosys-abc cec` formally proves bit-exact Boolean equivalence.
    bool exportCecFile(const CircuitGraph& graph, const std::string& filepath) const;
    std::string exportCecString(const CircuitGraph& graph) const;

private:
    const PDKLibrary& pdk_;
};

} // namespace fluxsynth
