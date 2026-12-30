#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include <string>

namespace fluxsynth {

// Zero-dependency C++20 reader for flat Yosys JSON netlists (`write_json`)
// Preserves exact PI/PO bit ordering, decomposes primitive logic cells into
// {AND2, OR2, XOR2, XNOR2, NOT}, and strictly tags sequential FFs as ARCH_DFF.
class YosysJsonReader {
public:
    bool readFile(const std::string& filepath, CircuitGraph& graph);
    bool readString(const std::string& content, CircuitGraph& graph);
    const std::string& getLastError() const { return last_error_; }

private:
    std::string last_error_;
};

} // namespace fluxsynth
