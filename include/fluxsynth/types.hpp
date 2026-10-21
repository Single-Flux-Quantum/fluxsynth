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
    WIRE,         // Intermediate wire/buffer
    AND2,         // 2-input AND
    OR2,          // 2-input OR
    XOR2,         // 2-input XOR
    NOT,          // Inverter
    MAJ3,         // 3-input Majority gate
    DFF,          // Delay Flip-Flop (GLP pipeline register)
    TFF,          // Toggle Flip-Flop
    SPLIT,        // 1-to-2 Active Superconducting Splitter
    JTL,          // Josephson Transmission Line delay buffer
    BDD_SWITCH    // Asynchronous RSFQ BDD 1-to-2 switch cell
};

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
        case NodeType::NOT: return "NOT";
        case NodeType::MAJ3: return "MAJ3";
        case NodeType::DFF: return "DFF";
        case NodeType::TFF: return "TFF";
        case NodeType::SPLIT: return "SPLIT";
        case NodeType::JTL: return "JTL";
        case NodeType::BDD_SWITCH: return "BDD_SWITCH";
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

// Flat, cache-friendly node representation for high-performance & GPU/CUDA compatibility
struct alignas(16) LogicNode {
    uint32_t id{0};
    NodeType type{NodeType::WIRE};
    uint16_t flags{0};             // Bit 0: negated input 0, Bit 1: negated input 1, etc.
    std::string name;              // Human-readable wire / instance identifier
    std::string mapped_cell;       // Target PDK cell (e.g., "AND2T", "DFFT")
    
    std::vector<uint32_t> fanin;   // Driving node IDs
    std::vector<uint32_t> fanout;  // Driven node IDs
    
    uint32_t level{0};             // Topological clock cycle level (GLP rank)
    double delay_ps{0.0};          // Physical propagation delay in picoseconds
    double area_um2{0.0};          // Cell physical footprint in square micrometers
    uint32_t num_jjs{0};           // Josephson junction count
};

// Target Cell Library Descriptor
struct CellInfo {
    std::string name;              // e.g. "AND2T", "OR2T", "XORT", "DFFT", "SPLIT"
    NodeType type{NodeType::WIRE};
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
    std::string clock_pin{"CLK"};
    double delay_ps{8.0};
    double area_um2{70.0 * 20.0};
    uint32_t num_jjs{6};
    std::string subckt_definition;
};

} // namespace fluxsynth
