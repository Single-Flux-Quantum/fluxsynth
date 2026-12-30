#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <iostream>

namespace fluxsynth {

enum class NodeType : uint16_t {
    PI = 0,       // Primary Input
    PO,           // Primary Output
    CONST_0,      // Constant 0
    CONST_1,      // Constant 1
    WIRE,         // Intermediate wire/buffer (retired/alias)
    AND2,         // 2-input AND (AND2T)
    OR2,          // 2-input OR (OR2T)
    XOR2,         // 2-input XOR (XORT)
    XNOR2,        // 2-input XNOR (XNORT)
    NOT,          // Inverter (NOTT)
    DFF,          // Path-Balancing Delay Flip-Flop (DFFT)
    BUF_DFF,      // Clocked Fanout-Capping Buffer DFF (DFFT, setup legalization)
    ARCH_DFF,     // Architectural RTL Flip-Flop (DFFT, strictly separated from balancing)
    SPLIT,        // 1-to-2 Unclocked Active Superconducting Splitter (SPLIT)
    JTL           // Unclocked Josephson Transmission Line Hold Buffer (JTLT)
};

inline bool isCombinationalGate(NodeType type) {
    return type == NodeType::AND2 || type == NodeType::OR2 ||
           type == NodeType::XOR2 || type == NodeType::XNOR2 ||
           type == NodeType::NOT;
}

inline bool isClockedCell(NodeType type) {
    return isCombinationalGate(type) || type == NodeType::DFF ||
           type == NodeType::BUF_DFF || type == NodeType::ARCH_DFF;
}

inline const char* nodeTypeToString(NodeType type) {
    switch (type) {
        case NodeType::PI: return "PI";
        case NodeType::PO: return "PO";
        case NodeType::CONST_0: return "CONST_0";
        case NodeType::CONST_1: return "CONST_1";
        case NodeType::WIRE: return "WIRE";
        case NodeType::AND2: return "AND2";
        case NodeType::OR2: return "OR2";
        case NodeType::XOR2: return "XOR2";
        case NodeType::XNOR2: return "XNOR2";
        case NodeType::NOT: return "NOT";
        case NodeType::DFF: return "DFF";
        case NodeType::BUF_DFF: return "BUF_DFF";
        case NodeType::ARCH_DFF: return "ARCH_DFF";
        case NodeType::SPLIT: return "SPLIT";
        case NodeType::JTL: return "JTL";
        default: return "UNKNOWN";
    }
}

enum class PDKType : uint8_t {
    MITLL_SFQ5EE = 0,
    AIST_CRAFTS,
    SIMIT_NB,
    GENERIC
};

inline const char* pdkTypeToString(PDKType pdk) {
    switch (pdk) {
        case PDKType::MITLL_SFQ5EE: return "mitll_sfq5ee";
        case PDKType::AIST_CRAFTS: return "aist_crafts";
        case PDKType::SIMIT_NB: return "simit_nb";
        case PDKType::GENERIC: return "generic";
        default: return "unknown";
    }
}

struct LogicNode {
    uint32_t id{0};
    NodeType type{NodeType::WIRE};
    uint16_t flags{0};
    std::string name;
    std::string mapped_cell;

    std::vector<uint32_t> fanin;
    std::vector<uint32_t> fanout;

    uint32_t level{0};
    double delay_ps{0.0};
    double area_um2{0.0};
    uint32_t num_jjs{0};
};

// Calibrated ColdFlux RSFQlib v2.1 PTL Standard Cell Descriptor
struct CellInfo {
    std::string name;
    NodeType type{NodeType::WIRE};
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
    std::string clock_pin{"CLK"};
    double clk_to_q_ps{9.4};     // Measured JoSIM v2.7 clk->Q (or prop delay for unclocked cells)
    double setup_ps{8.0};        // Input setup requirement before CLK
    double hold_ps{0.0};         // Positive hold window after CLK (NOTT = 10.0 ps)
    double area_um2{1400.0};     // Physical footprint (um^2)
    uint32_t num_jjs{16};        // Exact ColdFlux RSFQlib v2.1 JJ count
    double bias_ua{1072.0};      // Static DC bias current (uA)
    double power_uw{2.68};       // Static 4.2 K power at V_bias = 2.5 mV (uW)
};

} // namespace fluxsynth
