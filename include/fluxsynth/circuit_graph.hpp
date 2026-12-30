#pragma once

#include "fluxsynth/types.hpp"
#include "fluxsynth/pdk.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <optional>

namespace fluxsynth {

struct GraphStats {
    uint32_t num_pis{0};
    uint32_t num_pos{0};
    uint32_t num_gates{0};
    uint32_t num_splitters{0};
    uint32_t num_bal_dffs{0};    // Path-balancing DFFs (DFF + BUF_DFF)
    uint32_t num_buf_dffs{0};    // Clocked fanout-capping buffer DFFs (subset of bal_dffs)
    uint32_t num_arch_dffs{0};   // Architectural RTL flip-flops (strictly separated)
    uint32_t num_jtls{0};        // Unclocked JTL hold buffers
    uint32_t max_fanout{0};
    uint32_t logic_depth{0};
    uint32_t core_jjs{0};        // Logic + data splitters + DFFs + JTL hold buffers
    uint32_t clk_tree_jjs{0};    // Binary H-tree clock distribution (4*(N_clkd-1) JJs)
    uint32_t total_jjs{0};       // core_jjs (kept for backward compatibility)
    double total_area_um2{0.0};
    double core_power_mw{0.0};
    double clk_power_mw{0.0};
    double total_power_mw{0.0};
};

struct CSRGraph {
    std::vector<uint32_t> node_types;
    std::vector<uint32_t> fanin_offsets;
    std::vector<uint32_t> fanin_targets;
    std::vector<uint32_t> fanout_offsets;
    std::vector<uint32_t> fanout_targets;
    std::vector<uint32_t> levels;
};

class CircuitGraph {
public:
    CircuitGraph(std::string name = "top") : name_(std::move(name)) {}

    const std::string& getName() const { return name_; }
    void setName(const std::string& name) { name_ = name; }

    uint32_t addNode(NodeType type, const std::string& name = "");
    uint32_t addPI(const std::string& name);
    uint32_t addPO(const std::string& name, uint32_t driver_id);
    void addEdge(uint32_t src_id, uint32_t dst_id);
    void removeEdge(uint32_t src_id, uint32_t dst_id);
    void clearFanin(uint32_t dst_id);

    LogicNode& getNode(uint32_t id) { return nodes_.at(id); }
    const LogicNode& getNode(uint32_t id) const { return nodes_.at(id); }
    size_t size() const { return nodes_.size(); }
    size_t numNodes() const { return nodes_.size(); }
    const std::vector<LogicNode>& getNodes() const { return nodes_; }

    const std::vector<uint32_t>& getPIs() const { return primary_inputs_; }
    const std::vector<uint32_t>& getPOs() const { return primary_outputs_; }
    const std::vector<uint32_t>& getPrimaryOutputs() const { return primary_outputs_; }
    uint32_t getMaxLevel() const { return computeStats().logic_depth; }

    std::optional<uint32_t> findNodeByName(const std::string& name) const;

    bool topologicalSort(std::vector<uint32_t>& sorted_order) const;
    void computeLevels();
    GraphStats computeStats(const PDKLibrary* pdk = nullptr, double fclk_ghz = 20.0) const;
    bool validate(std::string& error_msg) const;

    // Bit-parallel combinational Boolean evaluation (treats DFF/BUF_DFF/SPLIT/JTL as identity)
    // Returns map of PO index -> bit value (0 or 1).
    std::vector<uint8_t> evaluateCombinational(const std::vector<uint8_t>& pi_bits) const;

    CSRGraph exportCSR() const;

private:
    std::string name_;
    std::vector<LogicNode> nodes_;
    std::vector<uint32_t> primary_inputs_;
    std::vector<uint32_t> primary_outputs_;
    std::unordered_map<std::string, uint32_t> name_to_id_;
};

} // namespace fluxsynth
