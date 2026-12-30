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
            *this = createMITLL_SFQ5ee();
            type_ = PDKType::GENERIC;
            name_ = "generic";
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

namespace {

PDKLibrary buildCalibratedColdFluxPDK(PDKType type,
                                      const std::string& name,
                                      double row_height_um,
                                      double delay_scale,
                                      double area_scale,
                                      double bias_scale) {
    PDKLibrary lib;
    // All cell JJ counts and baseline currents parsed directly from ColdFlux RSFQlib v2.1 PTL
    // (mitll_sfq5ee_cells.inc), with measured JoSIM v2.7 clk->Q delays and NOTT hold window.
    auto makeCell = [&](const std::string& cname, NodeType nt,
                        std::vector<std::string> ins, std::vector<std::string> outs,
                        const std::string& clk, double clk2q, double setup, double hold,
                        double area, uint32_t jjs, double bias_ua) {
        CellInfo c;
        c.name = cname;
        c.type = nt;
        c.inputs = std::move(ins);
        c.outputs = std::move(outs);
        c.clock_pin = clk;
        c.clk_to_q_ps = clk2q * delay_scale;
        c.setup_ps = setup * delay_scale;
        c.hold_ps = hold * delay_scale;
        c.area_um2 = area * area_scale;
        c.num_jjs = jjs;
        c.bias_ua = bias_ua * bias_scale;
        c.power_uw = c.bias_ua * 2.5e-3; // P_static = I_bias * 2.5 mV (uW)
        lib.addCell(c);
    };

    makeCell("AND2T", NodeType::AND2, {"A", "B", "CLK"}, {"Q"}, "CLK",  9.3, 8.0,  0.0, 1400.0, 16, 1072.0);
    makeCell("OR2T",  NodeType::OR2,  {"A", "B", "CLK"}, {"Q"}, "CLK",  6.2, 8.0,  0.0, 1400.0, 14, 1047.0);
    makeCell("XORT",  NodeType::XOR2, {"A", "B", "CLK"}, {"Q"}, "CLK",  9.5, 8.0,  0.0, 1400.0, 18, 1148.0);
    makeCell("XNORT", NodeType::XNOR2,{"A", "B", "CLK"}, {"Q"}, "CLK", 21.9, 8.0, 17.5, 1400.0, 18, 1646.0);
    makeCell("NOTT",  NodeType::NOT,  {"A", "CLK"},      {"Q"}, "CLK", 15.5, 8.0, 10.0, 1400.0, 12, 1045.0);
    makeCell("DFFT",  NodeType::DFF,  {"D", "CLK"},      {"Q"}, "CLK", 12.9, 8.0,  0.0, 1400.0, 10, 1230.0);
    makeCell("DFFT",  NodeType::BUF_DFF,  {"D", "CLK"},  {"Q"}, "CLK", 12.9, 8.0,  0.0, 1400.0, 10, 1230.0);
    makeCell("DFFT",  NodeType::ARCH_DFF, {"D", "CLK"},  {"Q"}, "CLK", 12.9, 8.0,  0.0, 1400.0, 10, 1230.0);
    makeCell("SPLIT", NodeType::SPLIT,{"A"},             {"Q1", "Q2"}, "", 9.6, 0.0, 0.0, 700.0, 4, 595.0);
    // Single-stage 3-JJ JTLT hold buffer (+7.7 ps, 0 clock cycles)
    makeCell("JTLT",  NodeType::JTL,  {"A"},             {"Q"}, "", 7.7, 0.0, 0.0, 700.0, 3, 427.0);

    (void)type;
    (void)name;
    (void)row_height_um;
    return lib;
}

} // namespace

PDKLibrary PDKLibrary::createMITLL_SFQ5ee() {
    PDKLibrary lib = buildCalibratedColdFluxPDK(PDKType::MITLL_SFQ5EE, "mitll_sfq5ee", 70.0, 1.00, 1.00, 1.00);
    lib.type_ = PDKType::MITLL_SFQ5EE;
    lib.name_ = "mitll_sfq5ee";
    lib.row_height_um_ = 70.0;
    return lib;
}

PDKLibrary PDKLibrary::createAIST_CRAFTS() {
    // AIST CRAFTS 4-Nb 10 kA/cm^2 calibrated ColdFlux PTL parity scaling
    PDKLibrary lib = buildCalibratedColdFluxPDK(PDKType::AIST_CRAFTS, "aist_crafts", 60.0, 1.08, 0.86, 1.00);
    lib.type_ = PDKType::AIST_CRAFTS;
    lib.name_ = "aist_crafts";
    lib.row_height_um_ = 60.0;
    return lib;
}

PDKLibrary PDKLibrary::createSIMIT_Nb() {
    // SIMIT Nb03P planarized 10 kA/cm^2 calibrated ColdFlux PTL parity scaling
    PDKLibrary lib = buildCalibratedColdFluxPDK(PDKType::SIMIT_NB, "simit_nb", 65.0, 1.05, 0.93, 1.00);
    lib.type_ = PDKType::SIMIT_NB;
    lib.name_ = "simit_nb";
    lib.row_height_um_ = 65.0;
    return lib;
}

} // namespace fluxsynth
