#pragma once

#include "fluxsynth/types.hpp"
#include <unordered_map>
#include <string>

namespace fluxsynth {

class PDKLibrary {
public:
    PDKLibrary() = default;
    explicit PDKLibrary(PDKType type);

    PDKType getType() const { return type_; }
    const std::string& getName() const { return name_; }
    double getRowHeight() const { return row_height_um_; }

    void addCell(const CellInfo& cell);
    const CellInfo* getCell(NodeType type) const;
    const CellInfo* getCellByName(const std::string& name) const;
    const std::unordered_map<std::string, CellInfo>& getAllCells() const { return cells_by_name_; }

    static PDKLibrary createMITLL_SFQ5ee();
    static PDKLibrary createAIST_CRAFTS();
    static PDKLibrary createSIMIT_Nb();

private:
    PDKType type_{PDKType::GENERIC};
    std::string name_{"generic"};
    double row_height_um_{70.0};
    std::unordered_map<NodeType, CellInfo> cells_by_type_;
    std::unordered_map<std::string, CellInfo> cells_by_name_;
};

} // namespace fluxsynth
