#pragma once

#include "fluxsynth/circuit_graph.hpp"
#include "fluxsynth/pdk.hpp"
#include <vector>
#include <set>
#include <unordered_map>
#include <cstdint>

namespace fluxsynth {

struct PBMapStats {
    uint32_t total_cuts_enumerated{0};
    uint32_t mapped_cells{0};
    uint32_t dffs_inserted{0};
    uint32_t dffs_saved_vs_naive{0};
    double total_area_um2{0.0};
    uint32_t total_jjs{0};
    uint32_t max_depth{0};
};

struct PBMapConfig {
    uint32_t max_cut_size{4};          // K-feasible cut size (e.g., 2, 3, or 4)
    double lambda_balancing{1.2};       // Balancing penalty factor in cost function
    bool verbose{false};
};

// Represents a K-feasible cut for a logic node
struct Cut {
    std::vector<uint32_t> leaves;      // Driving leaf node IDs
    NodeType matched_type{NodeType::WIRE};
    std::string cell_name;
    uint32_t level{0};                 // Output arrival level
    double area{0.0};
    double cost{0.0};
    uint32_t skew_dffs{0};             // DFFs needed to balance leaves
};

class PBMapEngine {
public:
    PBMapEngine(const PDKLibrary& pdk, PBMapConfig config = PBMapConfig{})
        : pdk_(pdk), config_(config) {}

    // Run PBMap joint cut mapping and path-balancing synthesis
    bool mapAndBalance(CircuitGraph& graph, PBMapStats* stats = nullptr);

private:
    const PDKLibrary& pdk_;
    PBMapConfig config_;

    // Generate K-feasible cuts for all nodes in topological order
    void enumerateCuts(const CircuitGraph& graph,
                       const std::vector<uint32_t>& top_order,
                       std::unordered_map<uint32_t, std::vector<Cut>>& all_cuts);

    // Evaluate the PBMap cost function for a candidate cut
    Cut evaluateCut(const CircuitGraph& graph,
                    uint32_t node_id,
                    const std::vector<uint32_t>& leaf_set,
                    const std::unordered_map<uint32_t, Cut>& best_cut_map);

    // Cover graph from Primary Outputs using the best cuts
    void coverAndBalance(CircuitGraph& graph,
                         const std::vector<uint32_t>& top_order,
                         const std::unordered_map<uint32_t, Cut>& best_cut_map,
                         PBMapStats* stats);
};

} // namespace fluxsynth
