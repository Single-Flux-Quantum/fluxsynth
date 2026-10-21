#pragma once

#include "fluxsynth/types.hpp"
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
    uint32_t num_dffs{0};
    uint32_t max_fanout{0};
    uint32_t logic_depth{0};
    uint32_t total_jjs{0};
    double total_area_um2{0.0};
};

// GPU-compatible Compressed Sparse Row (CSR) Graph view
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

    // Graph algorithms
    bool topologicalSort(std::vector<uint32_t>& sorted_order) const;
    void computeLevels();
    GraphStats computeStats() const;
    bool validate(std::string& error_msg) const;

    // GPU / Parallel export
    CSRGraph exportCSR() const;

private:
    std::string name_;
    std::vector<LogicNode> nodes_;
    std::vector<uint32_t> primary_inputs_;
    std::vector<uint32_t> primary_outputs_;
    std::unordered_map<std::string, uint32_t> name_to_id_;
};

} // namespace fluxsynth
