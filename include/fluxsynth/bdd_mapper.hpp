#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <memory>
#include <cstdint>

namespace fluxsynth {

struct BddNode {
    int id{-1};
    int var{-1};              // Variable index (0 to num_vars - 1)
    std::string var_name;
    int low{-1};              // Child ID when var = 0
    int high{-1};             // Child ID when var = 1
};

struct BddStats {
    uint32_t original_gates{0};
    uint32_t bdd_nodes_created{0};
    uint32_t bdd_switches_mapped{0};
    uint32_t redundant_nodes_pruned{0};
    double total_area_um2{0.0};
    uint32_t total_jjs{0};
};

class BddSFQMapper {
public:
    explicit BddSFQMapper(const PDKLibrary& pdk) : pdk_(pdk) {}

    // Map a combinational Boolean circuit graph into asynchronous RSFQ BDD switch cells
    bool mapToBddSwitches(CircuitGraph& graph, BddStats* stats = nullptr);

    // Build an ROBDD from a truth table
    int buildFromTruthTable(const std::vector<std::string>& var_names,
                            const std::vector<bool>& truth_table);

    const std::vector<BddNode>& getNodes() const { return bdd_table_; }

private:
    [[maybe_unused]] const PDKLibrary& pdk_;
    std::vector<BddNode> bdd_table_;
    std::unordered_map<std::string, int> unique_table_;

    int getOrCreateNode(int var, const std::string& var_name, int low, int high);
};

} // namespace fluxsynth
