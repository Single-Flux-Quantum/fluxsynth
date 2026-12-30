#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include <string>
#include <unordered_map>
#include <vector>

namespace fluxsynth {

struct ParserOptions {
    std::unordered_map<std::string, int> parameters{{"DATA_WIDTH", 8}};
    std::string top_module;
};

class VerilogParser {
public:
    VerilogParser() = default;

    // Parse Verilog file into CircuitGraph
    bool parseFile(const std::string& filepath, CircuitGraph& graph, const ParserOptions& options = {});

    // Parse Verilog string into CircuitGraph
    bool parseString(const std::string& content, CircuitGraph& graph, const ParserOptions& options = {});

    const std::string& getLastError() const { return last_error_; }

private:
    std::string last_error_;

    bool parseInternal(const std::string& content, CircuitGraph& graph, const ParserOptions& options);
};

} // namespace fluxsynth
