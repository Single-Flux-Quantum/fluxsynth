#include "fluxsynth/pdk.hpp"

namespace fluxsynth {

PDKLibrary::PDKLibrary(PDKType type) : type_(type) {
    switch (type) {
        case PDKType::MITLL_SFQ5EE:
            *this = createMITLL_SFQ5ee();
            break;
        case PDKType::AIST_CRAFTS:
            *this = createAIST_CRAFTS();
            break;
        case PDKType::SIMIT_NB:
            *this = createSIMIT_Nb();
            break;
        case PDKType::GENERIC:
        default:
            name_ = "generic";
            row_height_um_ = 70.0;
            break;
    }
}

void PDKLibrary::addCell(const CellInfo& cell) {
    cells_by_type_[cell.type] = cell;
    cells_by_name_[cell.name] = cell;
}

const CellInfo* PDKLibrary::getCell(NodeType type) const {
    auto it = cells_by_type_.find(type);
    if (it != cells_by_type_.end()) {
        return &it->second;
    }
    return nullptr;
}

const CellInfo* PDKLibrary::getCellByName(const std::string& name) const {
    auto it = cells_by_name_.find(name);
    if (it != cells_by_name_.end()) {
        return &it->second;
    }
    return nullptr;
}

PDKLibrary PDKLibrary::createMITLL_SFQ5ee() {
    PDKLibrary lib;
    lib.type_ = PDKType::MITLL_SFQ5EE;
    lib.name_ = "mitll_sfq5ee";
    lib.row_height_um_ = 70.0;

    // AND2T
    CellInfo and2;
    and2.name = "AND2T";
    and2.type = NodeType::AND2;
    and2.inputs = {"A", "B", "CLK"};
    and2.outputs = {"Q"};
    and2.delay_ps = 9.0;
    and2.area_um2 = 1400.0;
    and2.num_jjs = 6;
    lib.addCell(and2);

    // OR2T
    CellInfo or2;
    or2.name = "OR2T";
    or2.type = NodeType::OR2;
    or2.inputs = {"A", "B", "CLK"};
    or2.outputs = {"Q"};
    or2.delay_ps = 8.5;
    or2.area_um2 = 1400.0;
    or2.num_jjs = 6;
    lib.addCell(or2);

    // XORT
    CellInfo xor2;
    xor2.name = "XORT";
    xor2.type = NodeType::XOR2;
    xor2.inputs = {"A", "B", "CLK"};
    xor2.outputs = {"Q"};
    xor2.delay_ps = 9.5;
    xor2.area_um2 = 1400.0;
    xor2.num_jjs = 7;
    lib.addCell(xor2);

    // NOTT
    CellInfo not_gate;
    not_gate.name = "NOTT";
    not_gate.type = NodeType::NOT;
    not_gate.inputs = {"A", "CLK"};
    not_gate.outputs = {"Q"};
    not_gate.delay_ps = 8.0;
    not_gate.area_um2 = 1400.0;
    not_gate.num_jjs = 5;
    lib.addCell(not_gate);

    // DFFT (Balancing buffer / register)
    CellInfo dff;
    dff.name = "DFFT";
    dff.type = NodeType::DFF;
    dff.inputs = {"D", "CLK"};
    dff.outputs = {"Q"};
    dff.delay_ps = 7.5;
    dff.area_um2 = 1400.0;
    dff.num_jjs = 4;
    lib.addCell(dff);

    // SPLIT (Active 1-to-2 Splitter)
    CellInfo split;
    split.name = "SPLIT";
    split.type = NodeType::SPLIT;
    split.inputs = {"A"};
    split.outputs = {"Q1", "Q2"};
    split.delay_ps = 8.0;
    split.area_um2 = 700.0;
    split.num_jjs = 4;
    lib.addCell(split);

    // JTLT
    CellInfo jtl;
    jtl.name = "JTLT";
    jtl.type = NodeType::JTL;
    jtl.inputs = {"A"};
    jtl.outputs = {"Q"};
    jtl.delay_ps = 4.0;
    jtl.area_um2 = 700.0;
    jtl.num_jjs = 2;
    lib.addCell(jtl);

    return lib;
}

PDKLibrary PDKLibrary::createAIST_CRAFTS() {
    PDKLibrary lib;
    lib.type_ = PDKType::AIST_CRAFTS;
    lib.name_ = "aist_crafts";
    lib.row_height_um_ = 60.0;

    CellInfo and2{"AND", NodeType::AND2, {"A", "B", "CLK"}, {"Q"}, "CLK", 7.5, 1200.0, 6, ""};
    CellInfo or2{"OR", NodeType::OR2, {"A", "B", "CLK"}, {"Q"}, "CLK", 7.0, 1200.0, 6, ""};
    CellInfo xor2{"XOR", NodeType::XOR2, {"A", "B", "CLK"}, {"Q"}, "CLK", 8.0, 1200.0, 7, ""};
    CellInfo not_gate{"INV", NodeType::NOT, {"A", "CLK"}, {"Q"}, "CLK", 6.5, 1200.0, 5, ""};
    CellInfo dff{"DFF", NodeType::DFF, {"D", "CLK"}, {"Q"}, "CLK", 6.0, 1200.0, 4, ""};
    CellInfo split{"SPLIT", NodeType::SPLIT, {"A"}, {"Q1", "Q2"}, "", 6.5, 600.0, 4, ""};
    CellInfo jtl{"JTL", NodeType::JTL, {"A"}, {"Q"}, "", 3.5, 600.0, 2, ""};

    lib.addCell(and2);
    lib.addCell(or2);
    lib.addCell(xor2);
    lib.addCell(not_gate);
    lib.addCell(dff);
    lib.addCell(split);
    lib.addCell(jtl);

    return lib;
}

PDKLibrary PDKLibrary::createSIMIT_Nb() {
    PDKLibrary lib;
    lib.type_ = PDKType::SIMIT_NB;
    lib.name_ = "simit_nb";
    lib.row_height_um_ = 65.0;

    CellInfo and2{"SIMIT_AND", NodeType::AND2, {"A", "B", "CLK"}, {"Q"}, "CLK", 8.0, 1300.0, 6, ""};
    CellInfo or2{"SIMIT_OR", NodeType::OR2, {"A", "B", "CLK"}, {"Q"}, "CLK", 7.8, 1300.0, 6, ""};
    CellInfo xor2{"SIMIT_XOR", NodeType::XOR2, {"A", "B", "CLK"}, {"Q"}, "CLK", 8.5, 1300.0, 7, ""};
    CellInfo not_gate{"SIMIT_NOT", NodeType::NOT, {"A", "CLK"}, {"Q"}, "CLK", 7.0, 1300.0, 5, ""};
    CellInfo dff{"SIMIT_DFF", NodeType::DFF, {"D", "CLK"}, {"Q"}, "CLK", 7.0, 1300.0, 4, ""};
    CellInfo split{"SIMIT_SPLIT", NodeType::SPLIT, {"A"}, {"Q1", "Q2"}, "", 7.2, 650.0, 4, ""};
    CellInfo jtl{"SIMIT_JTL", NodeType::JTL, {"A"}, {"Q"}, "", 3.8, 650.0, 2, ""};

    lib.addCell(and2);
    lib.addCell(or2);
    lib.addCell(xor2);
    lib.addCell(not_gate);
    lib.addCell(dff);
    lib.addCell(split);
    lib.addCell(jtl);

    return lib;
}

} // namespace fluxsynth
