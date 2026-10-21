#include "fluxsynth/splitter_synthesizer.hpp"
#include <vector>
#include <queue>
#include <functional>

namespace fluxsynth {

bool SplitterSynthesizer::synthesize(CircuitGraph& graph) {
    // Snapshot existing node IDs since graph size will grow during insertion
    size_t original_size = graph.size();
    const CellInfo* split_cell = pdk_.getCell(NodeType::SPLIT);

    for (size_t i = 0; i < original_size; ++i) {
        uint32_t src_id = static_cast<uint32_t>(i);
        const auto& node = graph.getNode(src_id);

        if (node.fanout.size() > 1) {
            std::vector<uint32_t> targets = node.fanout;
            insertBinarySplitterTree(graph, src_id, targets);
        }
    }

    graph.computeLevels();
    return true;
}

void SplitterSynthesizer::insertBinarySplitterTree(CircuitGraph& graph, uint32_t src_id, const std::vector<uint32_t>& targets) {
    if (targets.size() <= 1) return;

    // Disconnect src from all targets
    for (uint32_t dst_id : targets) {
        graph.removeEdge(src_id, dst_id);
    }

    const CellInfo* split_cell = pdk_.getCell(NodeType::SPLIT);
    double delay = split_cell ? split_cell->delay_ps : 8.0;
    double area = split_cell ? split_cell->area_um2 : 700.0;
    uint32_t jjs = split_cell ? split_cell->num_jjs : 4;
    std::string cell_name = split_cell ? split_cell->name : "SPLIT";

    // Recursive helper to build balanced binary tree
    std::function<uint32_t(size_t, size_t)> buildTree = [&](size_t start, size_t end) -> uint32_t {
        size_t count = end - start;
        if (count == 1) {
            return targets[start];
        }

        uint32_t split_id = graph.addNode(NodeType::SPLIT, "split_" + std::to_string(src_id) + "_" + std::to_string(start) + "_" + std::to_string(end));
        auto& split_node = graph.getNode(split_id);
        split_node.mapped_cell = cell_name;
        split_node.delay_ps = delay;
        split_node.area_um2 = area;
        split_node.num_jjs = jjs;

        size_t mid = start + count / 2;
        uint32_t left_child = buildTree(start, mid);
        uint32_t right_child = buildTree(mid, end);

        graph.addEdge(split_id, left_child);
        graph.addEdge(split_id, right_child);

        return split_id;
    };

    uint32_t root_split = buildTree(0, targets.size());
    graph.addEdge(src_id, root_split);
}

} // namespace fluxsynth
