#include "fluxsynth/tech_mapper.hpp"

namespace fluxsynth {

bool TechMapper::map(CircuitGraph& graph) {
    for (size_t i = 0; i < graph.size(); ++i) {
        auto& node = graph.getNode(static_cast<uint32_t>(i));
        const CellInfo* cell = pdk_.getCell(node.type);
        if (cell) {
            node.mapped_cell = cell->name;
            node.delay_ps = cell->delay_ps;
            node.area_um2 = cell->area_um2;
            node.num_jjs = cell->num_jjs;
        } else {
            // For PI, PO, CONST, WIRE
            node.mapped_cell = nodeTypeToString(node.type);
            node.delay_ps = 0.0;
            node.area_um2 = 0.0;
            node.num_jjs = 0;
        }
    }
    return true;
}

} // namespace fluxsynth
