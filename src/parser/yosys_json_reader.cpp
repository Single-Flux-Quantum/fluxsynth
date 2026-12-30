#include "fluxsynth/yosys_json_reader.hpp"
#include <fstream>
#include <sstream>
#include <variant>
#include <map>
#include <unordered_map>
#include <cctype>
#include <algorithm>

namespace fluxsynth {

namespace {

struct JsonVal {
    using Object = std::vector<std::pair<std::string, JsonVal>>;
    using Array = std::vector<JsonVal>;
    std::variant<std::nullptr_t, bool, int64_t, double, std::string, Array, Object> v{nullptr};

    bool isObj() const { return std::holds_alternative<Object>(v); }
    bool isArr() const { return std::holds_alternative<Array>(v); }
    bool isStr() const { return std::holds_alternative<std::string>(v); }
    bool isInt() const { return std::holds_alternative<int64_t>(v); }

    const Object& asObj() const { return std::get<Object>(v); }
    const Array& asArr() const { return std::get<Array>(v); }
    const std::string& asStr() const { return std::get<std::string>(v); }
    int64_t asInt() const { return std::get<int64_t>(v); }

    const JsonVal* findKey(const std::string& k) const {
        if (!isObj()) return nullptr;
        for (const auto& kv : asObj()) {
            if (kv.first == k) return &kv.second;
        }
        return nullptr;
    }
};

class MiniJsonParser {
public:
    explicit MiniJsonParser(const std::string& s) : s_(s) {}

    bool parse(JsonVal& out, std::string& err) {
        skipWs();
        if (!parseVal(out, err)) return false;
        return true;
    }

private:
    const std::string& s_;
    size_t pos_{0};

    void skipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) pos_++;
    }

    bool parseVal(JsonVal& out, std::string& err) {
        skipWs();
        if (pos_ >= s_.size()) { err = "Unexpected EOF in JSON"; return false; }
        char c = s_[pos_];
        if (c == '{') return parseObj(out, err);
        if (c == '[') return parseArr(out, err);
        if (c == '"') {
            std::string str;
            if (!parseStr(str, err)) return false;
            out.v = std::move(str);
            return true;
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) { pos_ += 4; out.v = true; return true; }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) { pos_ += 5; out.v = false; return true; }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) { pos_ += 4; out.v = nullptr; return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNum(out, err);
        err = std::string("Unexpected character in JSON: ") + c;
        return false;
    }

    bool parseStr(std::string& out, std::string& err) {
        if (s_[pos_] != '"') { err = "Expected '\"'"; return false; }
        pos_++;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) { err = "Unterminated escape"; return false; }
                char e = s_[pos_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': pos_ = std::min(s_.size(), pos_ + 4); break;
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        err = "Unterminated string";
        return false;
    }

    bool parseNum(JsonVal& out, std::string& err) {
        size_t start = pos_;
        bool is_float = false;
        if (s_[pos_] == '-') pos_++;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) pos_++;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            is_float = true; pos_++;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) pos_++;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            is_float = true; pos_++;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) pos_++;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) pos_++;
        }
        std::string tok = s_.substr(start, pos_ - start);
        try {
            if (is_float) out.v = std::stod(tok);
            else out.v = static_cast<int64_t>(std::stoll(tok));
        } catch (...) {
            err = "Bad number: " + tok;
            return false;
        }
        return true;
    }

    bool parseArr(JsonVal& out, std::string& err) {
        pos_++; // '['
        JsonVal::Array arr;
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { pos_++; out.v = std::move(arr); return true; }
        while (pos_ < s_.size()) {
            JsonVal elem;
            if (!parseVal(elem, err)) return false;
            arr.push_back(std::move(elem));
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { pos_++; continue; }
            if (pos_ < s_.size() && s_[pos_] == ']') { pos_++; out.v = std::move(arr); return true; }
            err = "Expected ',' or ']' in array";
            return false;
        }
        err = "Unterminated array";
        return false;
    }

    bool parseObj(JsonVal& out, std::string& err) {
        pos_++; // '{'
        JsonVal::Object obj;
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { pos_++; out.v = std::move(obj); return true; }
        while (pos_ < s_.size()) {
            skipWs();
            std::string key;
            if (!parseStr(key, err)) return false;
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') { err = "Expected ':'"; return false; }
            pos_++;
            JsonVal val;
            if (!parseVal(val, err)) return false;
            obj.emplace_back(std::move(key), std::move(val));
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { pos_++; continue; }
            if (pos_ < s_.size() && s_[pos_] == '}') { pos_++; out.v = std::move(obj); return true; }
            err = "Expected ',' or '}' in object";
            return false;
        }
        err = "Unterminated object";
        return false;
    }
};

} // namespace

bool YosysJsonReader::readFile(const std::string& filepath, CircuitGraph& graph) {
    std::ifstream ifs(filepath);
    if (!ifs.is_open()) {
        last_error_ = "Cannot open JSON file: " + filepath;
        return false;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    return readString(ss.str(), graph);
}

bool YosysJsonReader::readString(const std::string& content, CircuitGraph& graph) {
    JsonVal root;
    MiniJsonParser parser(content);
    if (!parser.parse(root, last_error_)) return false;
    if (!root.isObj()) { last_error_ = "Root JSON is not object"; return false; }

    const JsonVal* mods_v = root.findKey("modules");
    if (!mods_v || !mods_v->isObj() || mods_v->asObj().empty()) {
        last_error_ = "No 'modules' object in Yosys JSON";
        return false;
    }

    // Pick top module (prefer attribute top=="0000...0001", else largest cells)
    std::string top_name;
    const JsonVal* top_mod = nullptr;
    size_t best_cells = 0;
    for (const auto& [mname, mval] : mods_v->asObj()) {
        if (!mval.isObj()) continue;
        bool is_top = false;
        if (const JsonVal* attr = mval.findKey("attributes")) {
            if (const JsonVal* topv = attr->findKey("top"); topv && topv->isStr()) {
                if (topv->asStr().find('1') != std::string::npos) is_top = true;
            }
        }
        size_t nc = 0;
        if (const JsonVal* cv = mval.findKey("cells"); cv && cv->isObj()) nc = cv->asObj().size();
        if (is_top || top_mod == nullptr || nc > best_cells) {
            top_name = mname;
            top_mod = &mval;
            best_cells = nc;
            if (is_top) break;
        }
    }

    if (!top_mod) { last_error_ = "No valid module in Yosys JSON"; return false; }
    graph = CircuitGraph(top_name);

    uint32_t c0_node = UINT32_MAX;
    uint32_t c1_node = UINT32_MAX;
    auto getConst0 = [&]() {
        if (c0_node == UINT32_MAX) c0_node = graph.addNode(NodeType::CONST_0, "const_0");
        return c0_node;
    };
    auto getConst1 = [&]() {
        if (c1_node == UINT32_MAX) c1_node = graph.addNode(NodeType::CONST_1, "const_1");
        return c1_node;
    };

    std::unordered_map<int64_t, uint32_t> bit_driver;
    struct PoEntry { std::string name; int64_t bit_int; std::string bit_str; bool is_int; };
    std::vector<PoEntry> po_entries;

    // 1. Parse ports in EXACT JSON insertion order (preserves AIGER / RTL port indices!)
    if (const JsonVal* ports_v = top_mod->findKey("ports"); ports_v && ports_v->isObj()) {
        for (const auto& [pname, pval] : ports_v->asObj()) {
            const JsonVal* dv = pval.findKey("direction");
            const JsonVal* bv = pval.findKey("bits");
            if (!dv || !bv || !dv->isStr() || !bv->isArr()) continue;
            const std::string& dir = dv->asStr();
            const auto& bits = bv->asArr();
            for (size_t b = 0; b < bits.size(); ++b) {
                std::string full_name = (bits.size() == 1) ? pname : (pname + "_" + std::to_string(b));
                if (dir == "input") {
                    if (bits[b].isInt()) {
                        int64_t bnum = bits[b].asInt();
                        if (bit_driver.find(bnum) == bit_driver.end()) {
                            uint32_t pid = graph.addPI(full_name);
                            bit_driver[bnum] = pid;
                        }
                    }
                } else if (dir == "output") {
                    PoEntry pe;
                    pe.name = full_name;
                    if (bits[b].isInt()) { pe.is_int = true; pe.bit_int = bits[b].asInt(); }
                    else { pe.is_int = false; pe.bit_str = bits[b].isStr() ? bits[b].asStr() : "0"; }
                    po_entries.push_back(std::move(pe));
                }
            }
        }
    }

    // Helper: create pending gate records so we can wire fanins after all drivers exist
    struct PendingCell {
        std::string name;
        std::string type;
        std::map<std::string, std::vector<JsonVal>> conns;
    };
    std::vector<PendingCell> pending;

    if (const JsonVal* cells_v = top_mod->findKey("cells"); cells_v && cells_v->isObj()) {
        for (const auto& [cname, cval] : cells_v->asObj()) {
            const JsonVal* tv = cval.findKey("type");
            const JsonVal* conv = cval.findKey("connections");
            if (!tv || !conv || !tv->isStr() || !conv->isObj()) continue;
            PendingCell pc;
            pc.name = cname;
            pc.type = tv->asStr();
            for (const auto& [pin, arrv] : conv->asObj()) {
                if (arrv.isArr()) pc.conns[pin] = arrv.asArr();
            }
            pending.push_back(std::move(pc));
        }
    }

    // First pass: instantiate output nodes for every cell and register bit_driver
    struct CellWireInfo {
        uint32_t node_id;
        std::string type;
        std::vector<JsonVal> in_bits;
    };
    std::vector<CellWireInfo> cell_wires;
    uint32_t aux_cnt = 0;

    auto registerOut = [&](const std::vector<JsonVal>& ybits, uint32_t nid) {
        if (!ybits.empty() && ybits[0].isInt()) {
            bit_driver[ybits[0].asInt()] = nid;
        }
    };

    for (const auto& pc : pending) {
        const auto& t = pc.type;
        auto getPin = [&](const std::string& p) -> const std::vector<JsonVal>& {
            static const std::vector<JsonVal> empty;
            auto it = pc.conns.find(p);
            return it == pc.conns.end() ? empty : it->second;
        };

        if (t == "$_AND_" || t == "AND2T") {
            uint32_t id = graph.addNode(NodeType::AND2, "g_" + std::to_string(aux_cnt++));
            const auto& y = !getPin("Y").empty() ? getPin("Y") : getPin("Q");
            registerOut(y, id);
            cell_wires.push_back({id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_OR_" || t == "OR2T") {
            uint32_t id = graph.addNode(NodeType::OR2, "g_" + std::to_string(aux_cnt++));
            const auto& y = !getPin("Y").empty() ? getPin("Y") : getPin("Q");
            registerOut(y, id);
            cell_wires.push_back({id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_XOR_" || t == "XORT") {
            uint32_t id = graph.addNode(NodeType::XOR2, "g_" + std::to_string(aux_cnt++));
            const auto& y = !getPin("Y").empty() ? getPin("Y") : getPin("Q");
            registerOut(y, id);
            cell_wires.push_back({id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_XNOR_" || t == "XNORT") {
            uint32_t id = graph.addNode(NodeType::XNOR2, "g_" + std::to_string(aux_cnt++));
            const auto& y = !getPin("Y").empty() ? getPin("Y") : getPin("Q");
            registerOut(y, id);
            cell_wires.push_back({id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_NOT_" || t == "NOTT") {
            uint32_t id = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            const auto& y = !getPin("Y").empty() ? getPin("Y") : getPin("Q");
            registerOut(y, id);
            cell_wires.push_back({id, "1IN", {getPin("A")[0]}});
        } else if (t == "$_NAND_") {
            uint32_t a_id = graph.addNode(NodeType::AND2, "g_" + std::to_string(aux_cnt++));
            uint32_t n_id = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            graph.addEdge(a_id, n_id);
            registerOut(getPin("Y"), n_id);
            cell_wires.push_back({a_id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_NOR_") {
            uint32_t o_id = graph.addNode(NodeType::OR2, "g_" + std::to_string(aux_cnt++));
            uint32_t n_id = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            graph.addEdge(o_id, n_id);
            registerOut(getPin("Y"), n_id);
            cell_wires.push_back({o_id, "2IN", {getPin("A")[0], getPin("B")[0]}});
        } else if (t == "$_ANDNOT_") {
            uint32_t nb = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            uint32_t a_id = graph.addNode(NodeType::AND2, "g_" + std::to_string(aux_cnt++));
            registerOut(getPin("Y"), a_id);
            cell_wires.push_back({nb, "1IN", {getPin("B")[0]}});
            cell_wires.push_back({a_id, "ANDNOT", {getPin("A")[0]}});
            graph.addEdge(nb, a_id);
        } else if (t == "$_ORNOT_") {
            uint32_t nb = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            uint32_t o_id = graph.addNode(NodeType::OR2, "g_" + std::to_string(aux_cnt++));
            registerOut(getPin("Y"), o_id);
            cell_wires.push_back({nb, "1IN", {getPin("B")[0]}});
            cell_wires.push_back({o_id, "ORNOT", {getPin("A")[0]}});
            graph.addEdge(nb, o_id);
        } else if (t == "$_MUX_") {
            // Y = (A & ~S) | (B & S)
            uint32_t ns = graph.addNode(NodeType::NOT, "g_" + std::to_string(aux_cnt++));
            uint32_t a0 = graph.addNode(NodeType::AND2, "g_" + std::to_string(aux_cnt++));
            uint32_t a1 = graph.addNode(NodeType::AND2, "g_" + std::to_string(aux_cnt++));
            uint32_t or_y = graph.addNode(NodeType::OR2, "g_" + std::to_string(aux_cnt++));
            graph.addEdge(ns, a0);
            graph.addEdge(a0, or_y);
            graph.addEdge(a1, or_y);
            registerOut(getPin("Y"), or_y);
            cell_wires.push_back({ns, "1IN", {getPin("S")[0]}});
            cell_wires.push_back({a0, "1IN", {getPin("A")[0]}});
            cell_wires.push_back({a1, "2IN", {getPin("B")[0], getPin("S")[0]}});
        } else if (t.find("DFF") != std::string::npos || t.find("dff") != std::string::npos) {
            const auto& qbits = getPin("Q");
            const auto& dbits = getPin("D");
            for (size_t b = 0; b < qbits.size(); ++b) {
                uint32_t fid = graph.addNode(NodeType::ARCH_DFF, "arch_dff_" + std::to_string(aux_cnt++));
                if (qbits[b].isInt()) bit_driver[qbits[b].asInt()] = fid;
                if (b < dbits.size()) cell_wires.push_back({fid, "1IN", {dbits[b]}});
            }
        }
    }

    auto resolveBit = [&](const JsonVal& bv) -> uint32_t {
        if (bv.isInt()) {
            auto it = bit_driver.find(bv.asInt());
            if (it != bit_driver.end()) return it->second;
            return getConst0();
        }
        if (bv.isStr() && bv.asStr() == "1") return getConst1();
        return getConst0();
    };

    // Second pass: wire all fanins
    for (const auto& cw : cell_wires) {
        for (const auto& bv : cw.in_bits) {
            graph.addEdge(resolveBit(bv), cw.node_id);
        }
    }

    // Third pass: wire all POs in exact order
    for (const auto& pe : po_entries) {
        uint32_t drv = pe.is_int
            ? (bit_driver.count(pe.bit_int) ? bit_driver[pe.bit_int] : getConst0())
            : (pe.bit_str == "1" ? getConst1() : getConst0());
        graph.addPO(pe.name, drv);
    }

    graph.computeLevels();
    return true;
}

} // namespace fluxsynth
