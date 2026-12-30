#include "fluxsynth/verilog_parser.hpp"
#include <fstream>
#include <sstream>
#include <cctype>
#include <algorithm>
#include <regex>
#include <stack>
#include <iostream>
#include <unordered_set>

namespace fluxsynth {

namespace {

// Helper: Strip single-line and multi-line comments
std::string stripComments(const std::string& input) {
    std::string output;
    output.reserve(input.size());
    bool in_line_comment = false;
    bool in_block_comment = false;

    for (size_t i = 0; i < input.size(); ++i) {
        if (in_line_comment) {
            if (input[i] == '\n') {
                in_line_comment = false;
                output += '\n';
            }
        } else if (in_block_comment) {
            if (input[i] == '*' && i + 1 < input.size() && input[i + 1] == '/') {
                in_block_comment = false;
                ++i;
            }
        } else {
            if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '/') {
                in_line_comment = true;
                ++i;
            } else if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '*') {
                in_block_comment = true;
                ++i;
            } else {
                output += input[i];
            }
        }
    }
    return output;
}

// Robust recursive-descent arithmetic expression evaluator for parameters and loop indices
class ExprEvaluator {
public:
    static int evaluate(const std::string& expr, const std::unordered_map<std::string, int>& vars) {
        ExprEvaluator eval(expr, vars);
        return eval.parseExpr();
    }

private:
    std::string src_;
    const std::unordered_map<std::string, int>& vars_;
    size_t pos_{0};

    ExprEvaluator(const std::string& expr, const std::unordered_map<std::string, int>& vars)
        : src_(expr), vars_(vars) {}

    void skipWhitespace() {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            pos_++;
        }
    }

    char peek() {
        skipWhitespace();
        if (pos_ < src_.size()) return src_[pos_];
        return '\0';
    }

    char get() {
        skipWhitespace();
        if (pos_ < src_.size()) return src_[pos_++];
        return '\0';
    }

    int parseExpr() {
        return parseShift();
    }

    int parseShift() {
        int lhs = parseAddSub();
        while (true) {
            skipWhitespace();
            if (pos_ + 1 < src_.size() && src_[pos_] == '<' && src_[pos_ + 1] == '<') {
                pos_ += 2;
                int rhs = parseAddSub();
                lhs = lhs << rhs;
            } else if (pos_ + 1 < src_.size() && src_[pos_] == '>' && src_[pos_ + 1] == '>') {
                pos_ += 2;
                int rhs = parseAddSub();
                lhs = lhs >> rhs;
            } else {
                break;
            }
        }
        return lhs;
    }

    int parseAddSub() {
        int lhs = parseMulDiv();
        while (true) {
            char op = peek();
            if (op == '+' || op == '-') {
                get();
                int rhs = parseMulDiv();
                if (op == '+') lhs += rhs;
                else lhs -= rhs;
            } else {
                break;
            }
        }
        return lhs;
    }

    int parseMulDiv() {
        int lhs = parseUnary();
        while (true) {
            char op = peek();
            if (op == '*' || op == '/' || op == '%') {
                get();
                int rhs = parseUnary();
                if (op == '*') lhs *= rhs;
                else if (op == '/') lhs = (rhs != 0 ? lhs / rhs : 0);
                else lhs = (rhs != 0 ? lhs % rhs : 0);
            } else {
                break;
            }
        }
        return lhs;
    }

    int parseUnary() {
        char op = peek();
        if (op == '+') {
            get();
            return parseUnary();
        }
        if (op == '-') {
            get();
            return -parseUnary();
        }
        if (op == '~') {
            get();
            return ~parseUnary();
        }
        return parsePrimary();
    }

    int parsePrimary() {
        skipWhitespace();
        if (peek() == '(') {
            get();
            int val = parseExpr();
            if (peek() == ')') get();
            return val;
        }

        // Check for identifier or function call
        if (std::isalpha(peek()) || peek() == '_' || peek() == '$') {
            std::string id;
            while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_' || src_[pos_] == '$')) {
                id += src_[pos_++];
            }
            if (id == "$clog2" || id == "log2") {
                skipWhitespace();
                if (peek() == '(') {
                    get();
                    int arg = parseExpr();
                    if (peek() == ')') get();
                    if (arg <= 1) return 1;
                    int r = 0;
                    int t = arg - 1;
                    while (t > 0) { t >>= 1; r++; }
                    return r;
                }
            }
            auto it = vars_.find(id);
            if (it != vars_.end()) {
                return it->second;
            }
            return 0; // Unrecognized identifier defaults to 0
        }

        // Check for number (including sized like 8'd8, 16'h2000, 1'b0)
        if (std::isdigit(peek())) {
            long long num = 0;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) {
                num = num * 10 + (src_[pos_++] - '0');
            }
            skipWhitespace();
            if (pos_ < src_.size() && src_[pos_] == '\'') {
                pos_++; // skip '
                char base = (pos_ < src_.size()) ? std::tolower(src_[pos_++]) : 'd';
                long long val = 0;
                if (base == 'h') {
                    while (pos_ < src_.size() && (std::isxdigit(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) {
                        if (src_[pos_] != '_') {
                            char c = src_[pos_];
                            int digit = (c >= '0' && c <= '9') ? (c - '0') : (std::tolower(c) - 'a' + 10);
                            val = val * 16 + digit;
                        }
                        pos_++;
                    }
                } else if (base == 'b') {
                    while (pos_ < src_.size() && (src_[pos_] == '0' || src_[pos_] == '1' || src_[pos_] == '_')) {
                        if (src_[pos_] != '_') {
                            val = val * 2 + (src_[pos_] - '0');
                        }
                        pos_++;
                    }
                } else if (base == 'd') {
                    while (pos_ < src_.size() && (std::isdigit(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) {
                        if (src_[pos_] != '_') {
                            val = val * 10 + (src_[pos_] - '0');
                        }
                        pos_++;
                    }
                }
                return static_cast<int>(val);
            }
            return static_cast<int>(num);
        }

        if (pos_ < src_.size()) pos_++;
        return 0;
    }
};

int evaluateSimpleExpr(const std::string& expr, const std::unordered_map<std::string, int>& vars) {
    if (expr.empty()) return 0;
    return ExprEvaluator::evaluate(expr, vars);
}

// Expression parser for bit-level Boolean and arithmetic formulas:
// ternary ? :, reduction |, &, equality ==, !=, bitwise &, |, ^, ~, addition +
class BooleanExprParser {
public:
    BooleanExprParser(CircuitGraph& graph, const std::unordered_map<std::string, uint32_t>& net_map)
        : graph_(graph), net_map_(net_map) {}

    uint32_t parseExpr(const std::string& expr) {
        tokenize(expr);
        token_idx_ = 0;
        return parseConditional();
    }

private:
    CircuitGraph& graph_;
    const std::unordered_map<std::string, uint32_t>& net_map_;
    std::vector<std::string> tokens_;
    size_t token_idx_{0};

    void tokenize(const std::string& s) {
        tokens_.clear();
        std::string cur;
        for (size_t i = 0; i < s.size(); ++i) {
            char c = s[i];
            if (std::isspace(static_cast<unsigned char>(c))) {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
            } else if (c == '=' && i + 1 < s.size() && s[i+1] == '=') {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
                tokens_.push_back("==");
                ++i;
            } else if (c == '!' && i + 1 < s.size() && s[i+1] == '=') {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
                tokens_.push_back("!=");
                ++i;
            } else if (c == '&' && i + 1 < s.size() && s[i+1] == '&') {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
                tokens_.push_back("&&");
                ++i;
            } else if (c == '|' && i + 1 < s.size() && s[i+1] == '|') {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
                tokens_.push_back("||");
                ++i;
            } else if (c == '&' || c == '|' || c == '^' || c == '~' || c == '!' || 
                       c == '(' || c == ')' || c == '?' || c == ':' || c == '+' || c == '-') {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
                tokens_.push_back(std::string(1, c));
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) tokens_.push_back(cur);
    }

    std::string peek() const {
        if (token_idx_ < tokens_.size()) return tokens_[token_idx_];
        return "";
    }

    std::string get() {
        if (token_idx_ < tokens_.size()) return tokens_[token_idx_++];
        return "";
    }

    uint32_t parseConditional() {
        uint32_t cond = parseLogicalOr();
        if (peek() == "?") {
            get(); // consume '?'
            uint32_t true_val = parseConditional();
            if (peek() == ":") get(); // consume ':'
            uint32_t false_val = parseConditional();

            // 2:1 Multiplexer: (cond & true_val) | (~cond & false_val)
            uint32_t not_cond = graph_.addNode(NodeType::NOT);
            graph_.addEdge(cond, not_cond);

            uint32_t and_true = graph_.addNode(NodeType::AND2);
            graph_.addEdge(cond, and_true);
            graph_.addEdge(true_val, and_true);

            uint32_t and_false = graph_.addNode(NodeType::AND2);
            graph_.addEdge(not_cond, and_false);
            graph_.addEdge(false_val, and_false);

            uint32_t mux_out = graph_.addNode(NodeType::OR2);
            graph_.addEdge(and_true, mux_out);
            graph_.addEdge(and_false, mux_out);
            return mux_out;
        }
        return cond;
    }

    uint32_t parseLogicalOr() {
        uint32_t lhs = parseBitwiseOr();
        while (peek() == "||") {
            get();
            uint32_t rhs = parseBitwiseOr();
            uint32_t gate_id = graph_.addNode(NodeType::OR2);
            graph_.addEdge(lhs, gate_id);
            graph_.addEdge(rhs, gate_id);
            lhs = gate_id;
        }
        return lhs;
    }

    uint32_t parseBitwiseOr() {
        uint32_t lhs = parseBitwiseXor();
        while (peek() == "|") {
            get();
            uint32_t rhs = parseBitwiseXor();
            uint32_t gate_id = graph_.addNode(NodeType::OR2);
            graph_.addEdge(lhs, gate_id);
            graph_.addEdge(rhs, gate_id);
            lhs = gate_id;
        }
        return lhs;
    }

    uint32_t parseBitwiseXor() {
        uint32_t lhs = parseBitwiseAnd();
        while (peek() == "^") {
            get();
            uint32_t rhs = parseBitwiseAnd();
            uint32_t gate_id = graph_.addNode(NodeType::XOR2);
            graph_.addEdge(lhs, gate_id);
            graph_.addEdge(rhs, gate_id);
            lhs = gate_id;
        }
        return lhs;
    }

    uint32_t parseBitwiseAnd() {
        uint32_t lhs = parseEquality();
        while (peek() == "&" || peek() == "&&") {
            get();
            uint32_t rhs = parseEquality();
            uint32_t gate_id = graph_.addNode(NodeType::AND2);
            graph_.addEdge(lhs, gate_id);
            graph_.addEdge(rhs, gate_id);
            lhs = gate_id;
        }
        return lhs;
    }

    uint32_t parseEquality() {
        uint32_t lhs = parseAddSub();
        while (peek() == "==" || peek() == "!=") {
            std::string op = get();
            uint32_t rhs = parseAddSub();
            uint32_t xor_id = graph_.addNode(NodeType::XOR2);
            graph_.addEdge(lhs, xor_id);
            graph_.addEdge(rhs, xor_id);
            if (op == "==") {
                uint32_t not_id = graph_.addNode(NodeType::NOT);
                graph_.addEdge(xor_id, not_id);
                lhs = not_id;
            } else {
                lhs = xor_id;
            }
        }
        return lhs;
    }

    uint32_t parseAddSub() {
        uint32_t lhs = parseUnary();
        while (peek() == "+" || peek() == "-") {
            get(); // consume '+' or '-'
            uint32_t rhs = parseUnary();
            // 1-bit full/half-adder sum slice: lhs ^ rhs
            uint32_t sum_id = graph_.addNode(NodeType::XOR2);
            graph_.addEdge(lhs, sum_id);
            graph_.addEdge(rhs, sum_id);
            lhs = sum_id;
        }
        return lhs;
    }

    uint32_t parseUnary() {
        if (peek() == "~" || peek() == "!") {
            get();
            uint32_t inner = parseUnary();
            uint32_t not_id = graph_.addNode(NodeType::NOT);
            graph_.addEdge(inner, not_id);
            return not_id;
        }
        // Unary reduction OR: |bus
        if (peek() == "|") {
            get();
            std::string token = get();
            std::vector<uint32_t> bits;
            for (int b = 0; b < 64; ++b) {
                auto it = net_map_.find(token + "[" + std::to_string(b) + "]");
                if (it != net_map_.end()) bits.push_back(it->second);
            }
            if (bits.empty()) {
                auto it = net_map_.find(token);
                if (it != net_map_.end()) bits.push_back(it->second);
            }
            if (bits.empty()) return graph_.addNode(NodeType::CONST_0);
            uint32_t curr = bits[0];
            for (size_t b = 1; b < bits.size(); ++b) {
                uint32_t g = graph_.addNode(NodeType::OR2);
                graph_.addEdge(curr, g);
                graph_.addEdge(bits[b], g);
                curr = g;
            }
            return curr;
        }
        // Unary reduction AND: &bus
        if (peek() == "&") {
            get();
            std::string token = get();
            std::vector<uint32_t> bits;
            for (int b = 0; b < 64; ++b) {
                auto it = net_map_.find(token + "[" + std::to_string(b) + "]");
                if (it != net_map_.end()) bits.push_back(it->second);
            }
            if (bits.empty()) {
                auto it = net_map_.find(token);
                if (it != net_map_.end()) bits.push_back(it->second);
            }
            if (bits.empty()) return graph_.addNode(NodeType::CONST_1);
            uint32_t curr = bits[0];
            for (size_t b = 1; b < bits.size(); ++b) {
                uint32_t g = graph_.addNode(NodeType::AND2);
                graph_.addEdge(curr, g);
                graph_.addEdge(bits[b], g);
                curr = g;
            }
            return curr;
        }
        return parsePrimary();
    }

    uint32_t parsePrimary() {
        if (peek() == "(") {
            get();
            uint32_t inner = parseConditional();
            if (peek() == ")") get();
            return inner;
        }
        std::string token = get();
        auto it = net_map_.find(token);
        if (it != net_map_.end()) {
            return it->second;
        }
        // Handle constant 0 / 1 / sized literals
        if (token == "0" || token == "1'b0" || token == "1'd0" || token == "4'b0000" || token == "8'b0") {
            return graph_.addNode(NodeType::CONST_0);
        }
        if (token == "1" || token == "1'b1" || token == "1'd1") {
            return graph_.addNode(NodeType::CONST_1);
        }
        if (token.find("'b") != std::string::npos || token.find("'d") != std::string::npos || token.find("'h") != std::string::npos) {
            int val = evaluateSimpleExpr(token, {});
            return graph_.addNode(val != 0 ? NodeType::CONST_1 : NodeType::CONST_0);
        }
        if (!token.empty() && std::all_of(token.begin(), token.end(), ::isdigit)) {
            int val = std::stoi(token);
            return graph_.addNode(val != 0 ? NodeType::CONST_1 : NodeType::CONST_0);
        }
        // Unrecognized wire: create node
        return graph_.addNode(NodeType::WIRE, token);
    }
};

// Helper to recursively unpack a Verilog concatenation {a, b, ...} or replication {N{a}}
std::vector<std::string> unpackConcatenation(
    const std::string& raw_concat,
    const std::unordered_map<std::string, std::pair<int, int>>& signal_ranges,
    const std::unordered_map<std::string, int>& params)
{
    std::string s = raw_concat;
    size_t first = s.find_first_not_of(" \t\r\n");
    size_t last = s.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    s = s.substr(first, last - first + 1);

    // If enclosed in { }, strip outer braces
    if (s.size() >= 2 && s.front() == '{' && s.back() == '}') {
        s = s.substr(1, s.size() - 2);
    }

    std::vector<std::string> result_bits;
    int brace_depth = 0;
    int paren_depth = 0;
    int bracket_depth = 0;
    size_t start = 0;
    std::vector<std::string> items;

    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '{') brace_depth++;
        else if (c == '}') brace_depth--;
        else if (c == '(') paren_depth++;
        else if (c == ')') paren_depth--;
        else if (c == '[') bracket_depth++;
        else if (c == ']') bracket_depth--;
        else if (c == ',' && brace_depth == 0 && paren_depth == 0 && bracket_depth == 0) {
            std::string item = s.substr(start, i - start);
            size_t f = item.find_first_not_of(" \t\r\n");
            size_t l = item.find_last_not_of(" \t\r\n");
            if (f != std::string::npos) items.push_back(item.substr(f, l - f + 1));
            start = i + 1;
        }
    }
    if (start < s.size()) {
        std::string item = s.substr(start);
        size_t f = item.find_first_not_of(" \t\r\n");
        size_t l = item.find_last_not_of(" \t\r\n");
        if (f != std::string::npos) items.push_back(item.substr(f, l - f + 1));
    }

    for (const auto& item : items) {
        // Check replication: { N { inner } }
        std::smatch m_rep;
        std::regex rep_regex(R"(^\{?\s*([^\{]+)\s*\{\s*([^\}]+)\s*\}\s*\}?$)");
        if (std::regex_match(item, m_rep, rep_regex)) {
            int rep_count = evaluateSimpleExpr(m_rep[1], params);
            std::string inner = m_rep[2];
            std::vector<std::string> inner_bits = unpackConcatenation(inner, signal_ranges, params);
            for (int r = 0; r < rep_count; ++r) {
                for (const auto& b : inner_bits) {
                    result_bits.push_back(b);
                }
            }
            continue;
        }

        // Check range slice: [~]? sig [ msb : lsb ]
        std::smatch m_slice;
        std::regex slice_regex(R"(^([~]?)\s*([A-Za-z_][A-Za-z0-9_]*)\s*\[\s*([^:]+)\s*:\s*([^\]]+)\s*\]$)");
        if (std::regex_match(item, m_slice, slice_regex)) {
            std::string prefix = m_slice[1];
            std::string sig = m_slice[2];
            int msb = evaluateSimpleExpr(m_slice[3], params);
            int lsb = evaluateSimpleExpr(m_slice[4], params);
            if (msb >= lsb) {
                for (int b = msb; b >= lsb; --b) {
                    result_bits.push_back(prefix + sig + "[" + std::to_string(b) + "]");
                }
            } else {
                for (int b = msb; b <= lsb; ++b) {
                    result_bits.push_back(prefix + sig + "[" + std::to_string(b) + "]");
                }
            }
            continue;
        }

        // Check bit index: [~]? sig [ idx ]
        std::smatch m_idx;
        std::regex idx_regex(R"(^([~]?)\s*([A-Za-z_][A-Za-z0-9_]*)\s*\[\s*([^\]]+)\s*\]$)");
        if (std::regex_match(item, m_idx, idx_regex)) {
            std::string prefix = m_idx[1];
            std::string sig = m_idx[2];
            int idx = evaluateSimpleExpr(m_idx[3], params);
            result_bits.push_back(prefix + sig + "[" + std::to_string(idx) + "]");
            continue;
        }

        // Check full bus: [~]? sig
        std::smatch m_bus;
        std::regex bus_regex(R"(^([~]?)\s*([A-Za-z_][A-Za-z0-9_]*)$)");
        if (std::regex_match(item, m_bus, bus_regex)) {
            std::string prefix = m_bus[1];
            std::string sig = m_bus[2];
            if (signal_ranges.count(sig)) {
                auto [high, low] = signal_ranges.at(sig);
                for (int b = high; b >= low; --b) {
                    result_bits.push_back(prefix + sig + "[" + std::to_string(b) + "]");
                }
                continue;
            }
        }

        // Scalar literal or expression (e.g. 1'b0, serial_in, etc.)
        result_bits.push_back(item);
    }
    return result_bits;
}

// Helper to synthesize an array multiplier: out = a * b
void synthesizeMultiplier(
    CircuitGraph& graph,
    std::unordered_map<std::string, uint32_t>& net_map,
    const std::string& out_bus, int out_high, int out_low,
    const std::string& a_bus, int a_high, int a_low,
    const std::string& b_bus, int b_high, int b_low,
    bool is_sequential)
{
    int w_a = a_high - a_low + 1;
    int w_b = b_high - b_low + 1;
    int out_w = out_high - out_low + 1;

    std::vector<std::vector<uint32_t>> pp(w_a, std::vector<uint32_t>(w_b, 0));
    for (int i = 0; i < w_a; ++i) {
        std::string a_name = a_bus + "[" + std::to_string(a_low + i) + "]";
        uint32_t a_node = net_map.count(a_name) ? net_map[a_name] : graph.addNode(NodeType::WIRE, a_name);
        for (int j = 0; j < w_b; ++j) {
            std::string b_name = b_bus + "[" + std::to_string(b_low + j) + "]";
            uint32_t b_node = net_map.count(b_name) ? net_map[b_name] : graph.addNode(NodeType::WIRE, b_name);
            uint32_t and_node = graph.addNode(NodeType::AND2);
            graph.addEdge(a_node, and_node);
            graph.addEdge(b_node, and_node);
            pp[i][j] = and_node;
        }
    }

    std::vector<uint32_t> col_sum(out_w, 0);
    std::vector<uint32_t> carries;

    for (int k = 0; k < out_w; ++k) {
        std::vector<uint32_t> terms = carries;
        carries.clear();
        for (int i = 0; i < w_a; ++i) {
            int j = k - i;
            if (j >= 0 && j < w_b) {
                terms.push_back(pp[i][j]);
            }
        }
        if (terms.empty()) {
            col_sum[k] = graph.addNode(NodeType::CONST_0);
        } else if (terms.size() == 1) {
            col_sum[k] = terms[0];
        } else {
            uint32_t current_sum = terms[0];
            for (size_t t = 1; t < terms.size(); ++t) {
                uint32_t next_t = terms[t];
                uint32_t ha_sum = graph.addNode(NodeType::XOR2);
                graph.addEdge(current_sum, ha_sum);
                graph.addEdge(next_t, ha_sum);

                uint32_t ha_carry = graph.addNode(NodeType::AND2);
                graph.addEdge(current_sum, ha_carry);
                graph.addEdge(next_t, ha_carry);

                current_sum = ha_sum;
                carries.push_back(ha_carry);
            }
            col_sum[k] = current_sum;
        }

        std::string bit_name = out_bus + "[" + std::to_string(out_low + k) + "]";
        if (is_sequential) {
            auto existing = net_map.find(bit_name);
            if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                uint32_t q_node = existing->second;
                if (!graph.getNode(q_node).fanin.empty()) graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                graph.addEdge(col_sum[k], q_node);
            } else {
                uint32_t q_node = graph.addNode(NodeType::DFF, bit_name);
                graph.addEdge(col_sum[k], q_node);
                net_map[bit_name] = q_node;
            }
        } else {
            net_map[bit_name] = col_sum[k];
            graph.getNode(col_sum[k]).name = bit_name;
        }
    }
}

// Helper to synthesize a logarithmic barrel shifter/rotator: out = data << amt or data >> amt
// Helper to build a logarithmic barrel shifter/rotator and return stage output node IDs
std::vector<uint32_t> buildBarrelShifter(
    CircuitGraph& graph,
    std::unordered_map<std::string, uint32_t>& net_map,
    int width,
    const std::string& data_bus, int data_high, int data_low,
    const std::string& shift_bus, int shift_high, int shift_low,
    bool is_left, bool is_rotate,
    int const_shift_amt = -1)
{
    std::vector<uint32_t> current_stage(width);
    for (int b = 0; b < width; ++b) {
        std::string d_name = data_bus + "[" + std::to_string(data_low + b) + "]";
        current_stage[b] = net_map.count(d_name) ? net_map[d_name] : graph.addNode(NodeType::WIRE, d_name);
    }

    if (const_shift_amt >= 0) {
        std::vector<uint32_t> next_stage(width);
        for (int b = 0; b < width; ++b) {
            if (is_left) {
                if (b >= const_shift_amt) next_stage[b] = current_stage[b - const_shift_amt];
                else if (is_rotate) next_stage[b] = current_stage[b - const_shift_amt + width];
                else next_stage[b] = graph.addNode(NodeType::CONST_0);
            } else {
                if (b + const_shift_amt < width) next_stage[b] = current_stage[b + const_shift_amt];
                else if (is_rotate) next_stage[b] = current_stage[b + const_shift_amt - width];
                else next_stage[b] = graph.addNode(NodeType::CONST_0);
            }
        }
        current_stage = next_stage;
    } else {
        int shift_w = shift_high - shift_low + 1;
        for (int s = 0; s < shift_w; ++s) {
            int shift_amt = 1 << s;
            std::string s_bit_name = shift_bus + "[" + std::to_string(shift_low + s) + "]";
            uint32_t ctrl_node = net_map.count(s_bit_name) ? net_map[s_bit_name] : graph.addNode(NodeType::WIRE, s_bit_name);
            
            uint32_t not_ctrl = graph.addNode(NodeType::NOT);
            graph.addEdge(ctrl_node, not_ctrl);

            std::vector<uint32_t> next_stage(width);
            for (int b = 0; b < width; ++b) {
                uint32_t in_0 = current_stage[b];
                uint32_t in_1 = 0;

                if (is_left) {
                    if (b >= shift_amt) {
                        in_1 = current_stage[b - shift_amt];
                    } else if (is_rotate) {
                        in_1 = current_stage[b - shift_amt + width];
                    } else {
                        in_1 = graph.addNode(NodeType::CONST_0);
                    }
                } else {
                    if (b + shift_amt < width) {
                        in_1 = current_stage[b + shift_amt];
                    } else if (is_rotate) {
                        in_1 = current_stage[b + shift_amt - width];
                    } else {
                        in_1 = graph.addNode(NodeType::CONST_0);
                    }
                }

                uint32_t and1 = graph.addNode(NodeType::AND2);
                graph.addEdge(ctrl_node, and1);
                graph.addEdge(in_1, and1);

                uint32_t and0 = graph.addNode(NodeType::AND2);
                graph.addEdge(not_ctrl, and0);
                graph.addEdge(in_0, and0);

                uint32_t mux = graph.addNode(NodeType::OR2);
                graph.addEdge(and1, mux);
                graph.addEdge(and0, mux);
                next_stage[b] = mux;
            }
            current_stage = next_stage;
        }
    }
    return current_stage;
}

// Helper to synthesize a logarithmic barrel shifter/rotator: out = data << amt or data >> amt
void synthesizeBarrelShifter(
    CircuitGraph& graph,
    std::unordered_map<std::string, uint32_t>& net_map,
    const std::string& out_bus, int out_high, int out_low,
    const std::string& data_bus, int data_high, int data_low,
    const std::string& shift_bus, int shift_high, int shift_low,
    bool is_left, bool is_rotate, bool is_sequential,
    int const_shift_amt = -1)
{
    int width = out_high - out_low + 1;
    auto stage = buildBarrelShifter(graph, net_map, width, data_bus, data_high, data_low, shift_bus, shift_high, shift_low, is_left, is_rotate, const_shift_amt);
    for (int b = 0; b < width; ++b) {
        std::string bit_name = out_bus + "[" + std::to_string(out_low + b) + "]";
        if (is_sequential) {
            auto existing = net_map.find(bit_name);
            if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                uint32_t q_node = existing->second;
                if (!graph.getNode(q_node).fanin.empty()) graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                graph.addEdge(stage[b], q_node);
            } else {
                uint32_t q_node = graph.addNode(NodeType::DFF, bit_name);
                graph.addEdge(stage[b], q_node);
                net_map[bit_name] = q_node;
            }
        } else {
            net_map[bit_name] = stage[b];
            graph.getNode(stage[b]).name = bit_name;
        }
    }
}

uint32_t makeMux(CircuitGraph& graph, uint32_t cond, uint32_t true_val, uint32_t false_val) {
    if (true_val == false_val) return true_val;
    if (graph.getNode(true_val).type == NodeType::CONST_1 && graph.getNode(false_val).type == NodeType::CONST_0) {
        return cond;
    }
    if (graph.getNode(true_val).type == NodeType::CONST_0 && graph.getNode(false_val).type == NodeType::CONST_1) {
        uint32_t not_c = graph.addNode(NodeType::NOT);
        graph.addEdge(cond, not_c);
        return not_c;
    }
    if (graph.getNode(false_val).type == NodeType::CONST_0) {
        uint32_t and_t = graph.addNode(NodeType::AND2);
        graph.addEdge(cond, and_t);
        graph.addEdge(true_val, and_t);
        return and_t;
    }
    if (graph.getNode(true_val).type == NodeType::CONST_0) {
        uint32_t not_c = graph.addNode(NodeType::NOT);
        graph.addEdge(cond, not_c);
        uint32_t and_f = graph.addNode(NodeType::AND2);
        graph.addEdge(not_c, and_f);
        graph.addEdge(false_val, and_f);
        return and_f;
    }
    if (graph.getNode(true_val).type == NodeType::CONST_1) {
        uint32_t or_node = graph.addNode(NodeType::OR2);
        graph.addEdge(cond, or_node);
        graph.addEdge(false_val, or_node);
        return or_node;
    }
    if (graph.getNode(false_val).type == NodeType::CONST_1) {
        uint32_t not_c = graph.addNode(NodeType::NOT);
        graph.addEdge(cond, not_c);
        uint32_t or_node = graph.addNode(NodeType::OR2);
        graph.addEdge(not_c, or_node);
        graph.addEdge(true_val, or_node);
        return or_node;
    }
    uint32_t not_cond = graph.addNode(NodeType::NOT);
    graph.addEdge(cond, not_cond);

    uint32_t and_t = graph.addNode(NodeType::AND2);
    graph.addEdge(cond, and_t);
    graph.addEdge(true_val, and_t);

    uint32_t and_f = graph.addNode(NodeType::AND2);
    graph.addEdge(not_cond, and_f);
    graph.addEdge(false_val, and_f);

    uint32_t mux = graph.addNode(NodeType::OR2);
    graph.addEdge(and_t, mux);
    graph.addEdge(and_f, mux);
    return mux;
}

std::string substituteIndices(const std::string& expr, const std::unordered_map<std::string, int>& params) {
    std::regex idx_regex(R"(([A-Za-z_][A-Za-z0-9_]*)\[\s*([^\]]+)\s*\])");
    std::string result;
    size_t last = 0;
    for (auto it = std::sregex_iterator(expr.begin(), expr.end(), idx_regex); it != std::sregex_iterator(); ++it) {
        result += expr.substr(last, it->position() - last);
        std::string sig = (*it)[1];
        std::string inner = (*it)[2];
        if (inner.find(':') != std::string::npos) {
            size_t c_pos = inner.find(':');
            std::string msb_str = inner.substr(0, c_pos);
            std::string lsb_str = inner.substr(c_pos + 1);
            int msb = evaluateSimpleExpr(msb_str, params);
            int lsb = evaluateSimpleExpr(lsb_str, params);
            result += sig + "[" + std::to_string(msb) + ":" + std::to_string(lsb) + "]";
        } else {
            int idx = evaluateSimpleExpr(inner, params);
            result += sig + "[" + std::to_string(idx) + "]";
        }
        last = it->position() + it->length();
    }
    result += expr.substr(last);
    return result;
}

class ProceduralParser {
public:
    ProceduralParser(
        CircuitGraph& graph,
        std::unordered_map<std::string, uint32_t>& net_map,
        const std::unordered_map<std::string, std::pair<int, int>>& signal_ranges,
        std::unordered_map<std::string, int>& params,
        std::unordered_set<std::string>& assigned_vars)
        : graph_(graph), net_map_(net_map), signal_ranges_(signal_ranges),
          params_(params), assigned_vars_(assigned_vars) {}

    void executeBlock(const std::string& body) {
        src_ = body;
        pos_ = 0;
        uint32_t broken_mask = 0;
        executeStatements(0, broken_mask);
    }

private:
    CircuitGraph& graph_;
    std::unordered_map<std::string, uint32_t>& net_map_;
    const std::unordered_map<std::string, std::pair<int, int>>& signal_ranges_;
    std::unordered_map<std::string, int>& params_;
    std::unordered_set<std::string>& assigned_vars_;
    std::string src_;
    size_t pos_{0};

    void skipWhitespace() {
        while (pos_ < src_.size()) {
            if (std::isspace(static_cast<unsigned char>(src_[pos_]))) {
                pos_++;
            } else if (pos_ + 1 < src_.size() && src_[pos_] == '/' && src_[pos_ + 1] == '/') {
                pos_ += 2;
                while (pos_ < src_.size() && src_[pos_] != '\n') pos_++;
            } else if (pos_ + 1 < src_.size() && src_[pos_] == '/' && src_[pos_ + 1] == '*') {
                pos_ += 2;
                while (pos_ < src_.size() && !(src_[pos_] == '*' && src_[pos_ + 1] == '/')) pos_++;
                if (pos_ + 1 < src_.size()) pos_ += 2;
            } else {
                break;
            }
        }
    }

    std::string peekWord() {
        skipWhitespace();
        size_t p = pos_;
        std::string word;
        while (p < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[p])) || src_[p] == '_' || src_[p] == '$')) {
            word += src_[p++];
        }
        return word;
    }

    bool matchWord(const std::string& expected) {
        skipWhitespace();
        size_t p = pos_;
        std::string word;
        while (p < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[p])) || src_[p] == '_' || src_[p] == '$')) {
            word += src_[p++];
        }
        if (word == expected) {
            pos_ = p;
            return true;
        }
        return false;
    }

    std::string parseBalanced(char open_c, char close_c) {
        skipWhitespace();
        if (pos_ >= src_.size() || src_[pos_] != open_c) return "";
        pos_++;
        int depth = 1;
        size_t start = pos_;
        while (pos_ < src_.size() && depth > 0) {
            if (src_[pos_] == open_c) depth++;
            else if (src_[pos_] == close_c) depth--;
            if (depth > 0) pos_++;
        }
        size_t len = pos_ - start;
        if (pos_ < src_.size() && src_[pos_] == close_c) pos_++;
        return src_.substr(start, len);
    }

    std::string parseBeginEnd() {
        skipWhitespace();
        if (!matchWord("begin")) return "";
        skipWhitespace();
        if (pos_ < src_.size() && src_[pos_] == ':') {
            pos_++;
            while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) pos_++;
        }
        int depth = 1;
        size_t start = pos_;
        while (pos_ < src_.size() && depth > 0) {
            std::string w = peekWord();
            if (w == "begin") {
                matchWord("begin");
                depth++;
            } else if (w == "end") {
                depth--;
                if (depth == 0) break;
                matchWord("end");
            } else {
                pos_++;
            }
        }
        size_t len = pos_ - start;
        matchWord("end");
        skipWhitespace();
        if (pos_ < src_.size() && src_[pos_] == ':') {
            pos_++;
            while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) pos_++;
        }
        return src_.substr(start, len);
    }

    void executeStatements(uint32_t path_cond, uint32_t& broken_mask) {
        while (pos_ < src_.size()) {
            skipWhitespace();
            if (pos_ >= src_.size()) break;

            std::string w = peekWord();
            if (w == "end" || w == "endcase") {
                break;
            }

            if (w == "if") {
                executeIf(path_cond, broken_mask);
            } else if (w == "for") {
                executeFor(path_cond, broken_mask);
            } else if (w == "case" || w == "casez" || w == "casex") {
                executeCase(path_cond, broken_mask);
            } else if (w == "begin") {
                matchWord("begin");
                skipWhitespace();
                if (pos_ < src_.size() && src_[pos_] == ':') {
                    pos_++;
                    while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) pos_++;
                }
                executeStatements(path_cond, broken_mask);
                matchWord("end");
            } else if (src_[pos_] == ';') {
                pos_++;
            } else {
                executeAssign(path_cond, broken_mask);
            }
        }
    }

    void executeSingleStatement(uint32_t path_cond, uint32_t& broken_mask) {
        skipWhitespace();
        std::string w = peekWord();
        if (w == "if") executeIf(path_cond, broken_mask);
        else if (w == "for") executeFor(path_cond, broken_mask);
        else if (w == "case" || w == "casez" || w == "casex") executeCase(path_cond, broken_mask);
        else if (w == "begin") {
            matchWord("begin");
            executeStatements(path_cond, broken_mask);
            matchWord("end");
        } else executeAssign(path_cond, broken_mask);
    }

    void executeIf(uint32_t path_cond, uint32_t& broken_mask) {
        matchWord("if");
        std::string cond_expr = parseBalanced('(', ')');
        std::string sub_cond = substituteIndices(cond_expr, params_);

        BooleanExprParser expr_parser(graph_, net_map_);
        uint32_t c_node = expr_parser.parseExpr(sub_cond);

        uint32_t then_cond = c_node;
        if (path_cond != 0) {
            uint32_t a = graph_.addNode(NodeType::AND2);
            graph_.addEdge(path_cond, a);
            graph_.addEdge(then_cond, a);
            then_cond = a;
        }
        if (broken_mask != 0) {
            uint32_t not_b = graph_.addNode(NodeType::NOT);
            graph_.addEdge(broken_mask, not_b);
            uint32_t a = graph_.addNode(NodeType::AND2);
            graph_.addEdge(then_cond, a);
            graph_.addEdge(not_b, a);
            then_cond = a;
        }

        skipWhitespace();
        if (peekWord() == "begin") {
            matchWord("begin");
            skipWhitespace();
            if (pos_ < src_.size() && src_[pos_] == ':') {
                pos_++;
                while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) pos_++;
            }
            executeStatements(then_cond, broken_mask);
            matchWord("end");
        } else {
            executeSingleStatement(then_cond, broken_mask);
        }

        skipWhitespace();
        if (matchWord("else")) {
            uint32_t not_c = graph_.addNode(NodeType::NOT);
            graph_.addEdge(c_node, not_c);

            uint32_t else_cond = not_c;
            if (path_cond != 0) {
                uint32_t a = graph_.addNode(NodeType::AND2);
                graph_.addEdge(path_cond, a);
                graph_.addEdge(else_cond, a);
                else_cond = a;
            }
            if (broken_mask != 0) {
                uint32_t not_b = graph_.addNode(NodeType::NOT);
                graph_.addEdge(broken_mask, not_b);
                uint32_t a = graph_.addNode(NodeType::AND2);
                graph_.addEdge(else_cond, a);
                graph_.addEdge(not_b, a);
                else_cond = a;
            }

            skipWhitespace();
            if (peekWord() == "if") {
                executeIf(else_cond, broken_mask);
            } else if (peekWord() == "begin") {
                matchWord("begin");
                skipWhitespace();
                if (pos_ < src_.size() && src_[pos_] == ':') {
                    pos_++;
                    while (pos_ < src_.size() && (std::isalnum(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '_')) pos_++;
                }
                executeStatements(else_cond, broken_mask);
                matchWord("end");
            } else {
                executeSingleStatement(else_cond, broken_mask);
            }
        }
    }

    void executeFor(uint32_t path_cond, uint32_t& broken_mask) {
        matchWord("for");
        std::string for_header = parseBalanced('(', ')');
        size_t sc1 = for_header.find(';');
        size_t sc2 = (sc1 != std::string::npos) ? for_header.find(';', sc1 + 1) : std::string::npos;
        if (sc1 == std::string::npos || sc2 == std::string::npos) return;

        std::string init_str = for_header.substr(0, sc1);
        std::string cond_str = for_header.substr(sc1 + 1, sc2 - sc1 - 1);
        std::string step_str = for_header.substr(sc2 + 1);

        auto trimStr = [](std::string& s) {
            size_t f = s.find_first_not_of(" \t\r\n");
            size_t l = s.find_last_not_of(" \t\r\n");
            if (f == std::string::npos) s.clear();
            else s = s.substr(f, l - f + 1);
        };
        trimStr(init_str);
        trimStr(cond_str);
        trimStr(step_str);

        std::smatch m_init;
        std::regex init_regex(R"(^\s*(?:integer\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.+?)\s*$)");
        if (!std::regex_match(init_str, m_init, init_regex)) return;
        std::string var_name = m_init[1];
        int start_val = evaluateSimpleExpr(m_init[2], params_);

        int step_val = 1;
        if (step_str.find('-') != std::string::npos) step_val = -1;

        std::smatch m_cond;
        std::regex cond_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(<=|>=|<|>|!=)\s*(.+?)\s*$)");
        if (!std::regex_match(cond_str, m_cond, cond_regex)) return;
        std::string op = m_cond[2];
        std::string end_expr = m_cond[3];

        auto checkCond = [&](int val) -> bool {
            int end_val = evaluateSimpleExpr(end_expr, params_);
            if (op == "<") return val < end_val;
            if (op == "<=") return val <= end_val;
            if (op == ">") return val > end_val;
            if (op == ">=") return val >= end_val;
            if (op == "!=") return val != end_val;
            return false;
        };

        skipWhitespace();
        std::string loop_body;
        if (peekWord() == "begin") {
            loop_body = parseBeginEnd();
        } else {
            size_t bstart = pos_;
            while (pos_ < src_.size() && src_[pos_] != ';') pos_++;
            if (pos_ < src_.size() && src_[pos_] == ';') pos_++;
            loop_body = src_.substr(bstart, pos_ - bstart);
        }

        uint32_t loop_broken = 0;
        int iter_limit = 0;
        for (int v = start_val; checkCond(v) && iter_limit < 512; v += step_val, ++iter_limit) {
            params_[var_name] = v;
            ProceduralParser sub_parser(graph_, net_map_, signal_ranges_, params_, assigned_vars_);
            sub_parser.src_ = loop_body;
            sub_parser.pos_ = 0;
            sub_parser.executeStatements(path_cond, loop_broken);
        }
    }

    void executeCase(uint32_t path_cond, uint32_t& broken_mask) {
        matchWord("case") || matchWord("casez") || matchWord("casex");
        std::string sel_expr = parseBalanced('(', ')');
        std::string sel_sub = substituteIndices(sel_expr, params_);

        size_t c_start = pos_;
        int depth = 1;
        while (pos_ < src_.size() && depth > 0) {
            std::string w = peekWord();
            if (w == "case" || w == "casez" || w == "casex") {
                matchWord(w);
                depth++;
            } else if (w == "endcase") {
                depth--;
                if (depth == 0) break;
                matchWord("endcase");
            } else {
                pos_++;
            }
        }
        std::string case_body = src_.substr(c_start, pos_ - c_start);
        matchWord("endcase");

        std::regex item_regex(R"(([0-9A-Za-z_'\[\]]+)\s*:\s*(?:begin\s*([\s\S]*?)\bend\b|([^;]+);))");
        for (auto it = std::sregex_iterator(case_body.begin(), case_body.end(), item_regex); it != std::sregex_iterator(); ++it) {
            std::string pat = (*it)[1];
            std::string stmts = (*it)[2].matched ? (*it)[2].str() : (*it)[3].str() + ";";

            std::string cond_str = "(" + sel_sub + " == " + pat + ")";
            BooleanExprParser expr_parser(graph_, net_map_);
            uint32_t c_node = expr_parser.parseExpr(cond_str);

            uint32_t item_cond = c_node;
            if (path_cond != 0) {
                uint32_t a = graph_.addNode(NodeType::AND2);
                graph_.addEdge(path_cond, a);
                graph_.addEdge(item_cond, a);
                item_cond = a;
            }

            ProceduralParser sub_parser(graph_, net_map_, signal_ranges_, params_, assigned_vars_);
            sub_parser.src_ = stmts;
            sub_parser.pos_ = 0;
            sub_parser.executeStatements(item_cond, broken_mask);
        }
    }

    void executeAssign(uint32_t path_cond, uint32_t& broken_mask) {
        size_t start = pos_;
        while (pos_ < src_.size() && src_[pos_] != ';') {
            pos_++;
        }
        std::string stmt = src_.substr(start, pos_ - start);
        if (pos_ < src_.size() && src_[pos_] == ';') pos_++;

        size_t eq_pos = stmt.find("<=");
        size_t op_len = 2;
        if (eq_pos == std::string::npos) {
            eq_pos = stmt.find('=');
            op_len = 1;
        }
        if (eq_pos == std::string::npos) return;

        std::string raw_lhs = stmt.substr(0, eq_pos);
        std::string raw_rhs = stmt.substr(eq_pos + op_len);

        auto trim = [](std::string& s) {
            size_t f = s.find_first_not_of(" \t\r\n");
            size_t l = s.find_last_not_of(" \t\r\n");
            if (f == std::string::npos) s.clear();
            else s = s.substr(f, l - f + 1);
        };
        trim(raw_lhs);
        trim(raw_rhs);

        // Break idiom: assignment to loop variable (e.g. i = -1) inside conditional
        if (params_.count(raw_lhs) && !signal_ranges_.count(raw_lhs)) {
            if (path_cond != 0) {
                if (broken_mask == 0) {
                    broken_mask = path_cond;
                } else {
                    uint32_t o = graph_.addNode(NodeType::OR2);
                    graph_.addEdge(broken_mask, o);
                    graph_.addEdge(path_cond, o);
                    broken_mask = o;
                }
            }
            return;
        }

        // Check if raw_rhs is dynamic shift: d << amt or d >> amt
        std::smatch m_sh;
        std::regex sh_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(<<|>>)\s*([A-Za-z_][A-Za-z0-9_]*|\d+)\s*$)");
        if (std::regex_match(raw_rhs, m_sh, sh_regex)) {
            std::string d_bus = m_sh[1];
            std::string op = m_sh[2];
            std::string s_operand = m_sh[3];
            bool is_left = (op == "<<");
            if (signal_ranges_.count(raw_lhs) && signal_ranges_.count(d_bus)) {
                auto [h, l] = signal_ranges_.at(raw_lhs);
                int width = h - l + 1;
                auto [dh, dl] = signal_ranges_.at(d_bus);
                if (signal_ranges_.count(s_operand)) {
                    auto [sh, sl] = signal_ranges_.at(s_operand);
                    auto stage = buildBarrelShifter(graph_, net_map_, width, d_bus, dh, dl, s_operand, sh, sl, is_left, false, -1);
                    for (int b = 0; b < width; ++b) {
                        assignBit(raw_lhs + "[" + std::to_string(l + b) + "]", stage[b], path_cond);
                    }
                    assigned_vars_.insert(raw_lhs);
                    return;
                } else if (std::all_of(s_operand.begin(), s_operand.end(), ::isdigit)) {
                    int c_amt = std::stoi(s_operand);
                    auto stage = buildBarrelShifter(graph_, net_map_, width, d_bus, dh, dl, "", 0, 0, is_left, false, c_amt);
                    for (int b = 0; b < width; ++b) {
                        assignBit(raw_lhs + "[" + std::to_string(l + b) + "]", stage[b], path_cond);
                    }
                    assigned_vars_.insert(raw_lhs);
                    return;
                }
            }
        }

        // Check if raw_rhs is rotate: (d << amt) | (d >> (W - amt)) or (d >> amt) | (d << (W - amt))
        if (raw_rhs.find("<<") != std::string::npos && raw_rhs.find(">>") != std::string::npos && signal_ranges_.count(raw_lhs)) {
            auto [h, l] = signal_ranges_.at(raw_lhs);
            int width = h - l + 1;
            std::regex rot_regex(R"(\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*(<<|>>)\s*([A-Za-z_][A-Za-z0-9_]*))");
            std::smatch m_rot;
            if (std::regex_search(raw_rhs, m_rot, rot_regex)) {
                std::string d_bus = m_rot[1];
                std::string op = m_rot[2];
                std::string s_operand = m_rot[3];
                bool is_left = (op == "<<");
                if (signal_ranges_.count(d_bus) && signal_ranges_.count(s_operand)) {
                    auto [dh, dl] = signal_ranges_.at(d_bus);
                    auto [sh, sl] = signal_ranges_.at(s_operand);
                    auto stage = buildBarrelShifter(graph_, net_map_, width, d_bus, dh, dl, s_operand, sh, sl, is_left, true, -1);
                    for (int b = 0; b < width; ++b) {
                        assignBit(raw_lhs + "[" + std::to_string(l + b) + "]", stage[b], path_cond);
                    }
                    assigned_vars_.insert(raw_lhs);
                    return;
                }
            }
        }

        // Substitute parameters in LHS and RHS
        std::string sub_lhs = substituteIndices(raw_lhs, params_);
        std::string sub_rhs = substituteIndices(raw_rhs, params_);

        // Vector assignment: LHS is full bus name
        if (sub_lhs.find('[') == std::string::npos && signal_ranges_.count(sub_lhs)) {
            assigned_vars_.insert(sub_lhs);
            auto [high, low] = signal_ranges_.at(sub_lhs);
            int width = high - low + 1;

            // 1. Replication {N{1'b0}} or constant 0 / 1'b0:
            if (sub_rhs == "0" || sub_rhs.find("1'b0") != std::string::npos || sub_rhs.find("b0") != std::string::npos) {
                for (int b = low; b <= high; ++b) {
                    uint32_t c0 = graph_.addNode(NodeType::CONST_0);
                    assignBit(sub_lhs + "[" + std::to_string(b) + "]", c0, path_cond);
                }
                return;
            }

            // 1.5 Replication {N{1'b1}} or constant 1'b1:
            if (sub_rhs.find("1'b1") != std::string::npos && sub_rhs.find('{') != std::string::npos) {
                for (int b = low; b <= high; ++b) {
                    uint32_t c1 = graph_.addNode(NodeType::CONST_1);
                    assignBit(sub_lhs + "[" + std::to_string(b) + "]", c1, path_cond);
                }
                return;
            }

            // 2. Integer constant slice: i[OUT_WIDTH-1:0]
            std::smatch m_islice;
            std::regex islice_regex(R"(^([A-Za-z_][A-Za-z0-9_]*|\d+)\s*\[\s*([^:]+)\s*:\s*([^\]]+)\s*\]$)");
            if (std::regex_match(sub_rhs, m_islice, islice_regex)) {
                std::string base_id = m_islice[1];
                if (params_.count(base_id) || std::all_of(base_id.begin(), base_id.end(), ::isdigit)) {
                    int int_val = params_.count(base_id) ? params_[base_id] : std::stoi(base_id);
                    int msb = evaluateSimpleExpr(m_islice[2], params_);
                    (void)msb;
                    int lsb = evaluateSimpleExpr(m_islice[3], params_);
                    for (int b = low; b <= high; ++b) {
                        int bit_idx = lsb + (b - low);
                        int bit_val = (int_val >> bit_idx) & 1;
                        uint32_t val_node = graph_.addNode(bit_val ? NodeType::CONST_1 : NodeType::CONST_0);
                        assignBit(sub_lhs + "[" + std::to_string(b) + "]", val_node, path_cond);
                    }
                    return;
                }
            }

            // 3. Integer constant value: e.g. DATA_WIDTH or DATA_WIDTH - 1 - i or i
            bool is_pure_int_expr = true;
            for (char c : sub_rhs) {
                if (c == '[' || c == ']' || c == '&' || c == '|' || c == '^' || c == '~' || c == '!') {
                    is_pure_int_expr = false;
                    break;
                }
            }
            if (is_pure_int_expr) {
                std::regex id_regex(R"([A-Za-z_][A-Za-z0-9_]*)");
                for (auto id_it = std::sregex_iterator(sub_rhs.begin(), sub_rhs.end(), id_regex); id_it != std::sregex_iterator(); ++id_it) {
                    std::string id = (*id_it)[0];
                    if (!params_.count(id)) {
                        is_pure_int_expr = false;
                        break;
                    }
                }
            }
            if (is_pure_int_expr) {
                int int_val = evaluateSimpleExpr(sub_rhs, params_);
                for (int b = low; b <= high; ++b) {
                    int bit_val = (int_val >> (b - low)) & 1;
                    uint32_t val_node = graph_.addNode(bit_val ? NodeType::CONST_1 : NodeType::CONST_0);
                    assignBit(sub_lhs + "[" + std::to_string(b) + "]", val_node, path_cond);
                }
                return;
            }

            // 4. Concatenation { ... }
            if (sub_rhs.find('{') != std::string::npos) {
                std::vector<std::string> rhs_bits = unpackConcatenation(sub_rhs, signal_ranges_, params_);
                if (!rhs_bits.empty()) {
                    for (int b = low; b <= high; ++b) {
                        std::string bit_name = sub_lhs + "[" + std::to_string(b) + "]";
                        size_t u_idx = high - b;
                        std::string bit_expr = (u_idx < rhs_bits.size() ? rhs_bits[u_idx] : "1'b0");
                        BooleanExprParser expr_parser(graph_, net_map_);
                        uint32_t d_node = expr_parser.parseExpr(bit_expr);
                        assignBit(bit_name, d_node, path_cond);
                    }
                    return;
                }
            }

            // 5. Vector bitwise binary op: a & b, a | b, a ^ b
            std::smatch m_vec_bin;
            std::regex vec_bin_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*([&|^])\s*([A-Za-z_][A-Za-z0-9_]*)\s*$)");
            if (std::regex_match(sub_rhs, m_vec_bin, vec_bin_regex)) {
                std::string opA = m_vec_bin[1];
                std::string bop = m_vec_bin[2];
                std::string opB = m_vec_bin[3];
                if (signal_ranges_.count(opA) && signal_ranges_.count(opB)) {
                    auto [ah, al] = signal_ranges_.at(opA);
                    auto [bh, bl] = signal_ranges_.at(opB);
                    for (int b = 0; b < width; ++b) {
                        std::string a_bit = opA + "[" + std::to_string(al + b) + "]";
                        std::string b_bit = opB + "[" + std::to_string(bl + b) + "]";
                        uint32_t a_node = net_map_.count(a_bit) ? net_map_[a_bit] : graph_.addNode(NodeType::WIRE, a_bit);
                        uint32_t b_node = net_map_.count(b_bit) ? net_map_[b_bit] : graph_.addNode(NodeType::WIRE, b_bit);
                        NodeType nt = (bop == "&" ? NodeType::AND2 : (bop == "|" ? NodeType::OR2 : NodeType::XOR2));
                        uint32_t g = graph_.addNode(nt);
                        graph_.addEdge(a_node, g);
                        graph_.addEdge(b_node, g);
                        assignBit(sub_lhs + "[" + std::to_string(low + b) + "]", g, path_cond);
                    }
                    return;
                }
            }

            // 6. Vector bitwise NOT: ~a
            std::smatch m_vec_not;
            std::regex vec_not_regex(R"(^\s*~\s*([A-Za-z_][A-Za-z0-9_]*)\s*$)");
            if (std::regex_match(sub_rhs, m_vec_not, vec_not_regex)) {
                std::string opA = m_vec_not[1];
                if (signal_ranges_.count(opA)) {
                    auto [ah, al] = signal_ranges_.at(opA);
                    for (int b = 0; b < width; ++b) {
                        std::string a_bit = opA + "[" + std::to_string(al + b) + "]";
                        uint32_t a_node = net_map_.count(a_bit) ? net_map_[a_bit] : graph_.addNode(NodeType::WIRE, a_bit);
                        uint32_t not_g = graph_.addNode(NodeType::NOT);
                        graph_.addEdge(a_node, not_g);
                        assignBit(sub_lhs + "[" + std::to_string(low + b) + "]", not_g, path_cond);
                    }
                    return;
                }
            }

            // 7. Another vector bus
            if (signal_ranges_.count(sub_rhs)) {
                auto [rh, rl] = signal_ranges_.at(sub_rhs);
                for (int b = 0; b < std::min(width, rh - rl + 1); ++b) {
                    std::string r_bit = sub_rhs + "[" + std::to_string(rl + b) + "]";
                    uint32_t r_node = net_map_.count(r_bit) ? net_map_[r_bit] : graph_.addNode(NodeType::WIRE, r_bit);
                    assignBit(sub_lhs + "[" + std::to_string(low + b) + "]", r_node, path_cond);
                }
                return;
            }
        }

        // Single-bit assignment
        assigned_vars_.insert(sub_lhs);
        BooleanExprParser expr_parser(graph_, net_map_);
        uint32_t rhs_node = expr_parser.parseExpr(sub_rhs);
        assignBit(sub_lhs, rhs_node, path_cond);
    }

    void assignBit(const std::string& bit_name, uint32_t new_node, uint32_t path_cond) {
        assigned_vars_.insert(bit_name);
        size_t brk = bit_name.find('[');
        if (brk != std::string::npos) {
            assigned_vars_.insert(bit_name.substr(0, brk));
        }
        if (path_cond == 0) {
            net_map_[bit_name] = new_node;
            if (graph_.getNode(new_node).type != NodeType::PI) {
                graph_.getNode(new_node).name = bit_name;
            }
        } else {
            uint32_t prev_node = net_map_.count(bit_name) ? net_map_[bit_name] : graph_.addNode(NodeType::CONST_0);
            uint32_t mux_node = makeMux(graph_, path_cond, new_node, prev_node);
            net_map_[bit_name] = mux_node;
            if (graph_.getNode(mux_node).type != NodeType::PI) {
                graph_.getNode(mux_node).name = bit_name;
            }
        }
    }
};

} // namespace

bool VerilogParser::parseFile(const std::string& filepath, CircuitGraph& graph, const ParserOptions& options) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        last_error_ = "Failed to open Verilog file: " + filepath;
        return false;
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return parseString(buffer.str(), graph, options);
}

bool VerilogParser::parseString(const std::string& content, CircuitGraph& graph, const ParserOptions& options) {
    return parseInternal(stripComments(content), graph, options);
}

bool VerilogParser::parseInternal(const std::string& cleaned_content, CircuitGraph& graph, const ParserOptions& options) {
    std::unordered_map<std::string, int> params = options.parameters;
    std::unordered_map<std::string, uint32_t> net_map;

    // 1. Extract parameter values if defined in Verilog (multi-pass resolution for expressions with parentheses)
    std::regex param_start_regex(R"(\b(?:parameter|localparam)\s+(?:(?:integer|signed|reg|wire|\[[^\]]+\])\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*=)");
    std::vector<std::pair<std::string, std::string>> raw_params;
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), param_start_regex);
         it != std::sregex_iterator(); ++it) {
        std::string p_name = (*it)[1];
        size_t p_val_start = it->position() + it->length();
        while (p_val_start < cleaned_content.size() && std::isspace(static_cast<unsigned char>(cleaned_content[p_val_start]))) {
            p_val_start++;
        }
        int p_depth = 0;
        size_t p_scan = p_val_start;
        while (p_scan < cleaned_content.size()) {
            char c = cleaned_content[p_scan];
            if (c == '(') {
                p_depth++;
            } else if (c == ')') {
                if (p_depth == 0) break;
                p_depth--;
            } else if ((c == ',' || c == ';') && p_depth == 0) {
                break;
            }
            p_scan++;
        }
        std::string p_val = cleaned_content.substr(p_val_start, p_scan - p_val_start);
        raw_params.emplace_back(p_name, p_val);
    }
    for (int pass = 0; pass < 8; ++pass) {
        for (const auto& [p_name, p_val] : raw_params) {
            if (params.find(p_name) == params.end() || pass > 0) {
                params[p_name] = evaluateSimpleExpr(p_val, params);
            }
        }
    }

    std::vector<std::string> po_names;
    std::unordered_map<std::string, std::pair<int, int>> signal_ranges;

    // Helper lambda to register an input or output port
    auto registerPort = [&](const std::string& direction, const std::string& range_str, const std::string& port_name) {
        if (port_name.empty() || port_name == "wire" || port_name == "reg" || port_name == "signed" || port_name == "integer") return;

        if (range_str.empty()) {
            if (direction == "input") {
                if (net_map.find(port_name) == net_map.end()) {
                    net_map[port_name] = graph.addPI(port_name);
                }
            } else {
                if (std::find(po_names.begin(), po_names.end(), port_name) == po_names.end()) {
                    po_names.push_back(port_name);
                }
            }
        } else {
            size_t colon_pos = range_str.find(':');
            int msb = 0;
            int lsb = 0;
            if (colon_pos != std::string::npos) {
                msb = evaluateSimpleExpr(range_str.substr(0, colon_pos), params);
                lsb = evaluateSimpleExpr(range_str.substr(colon_pos + 1), params);
            }
            int low = std::min(msb, lsb);
            int high = std::max(msb, lsb);
            signal_ranges[port_name] = {high, low};

            for (int bit = low; bit <= high; ++bit) {
                std::string bit_name = port_name + "[" + std::to_string(bit) + "]";
                if (direction == "input") {
                    if (net_map.find(bit_name) == net_map.end()) {
                        net_map[bit_name] = graph.addPI(bit_name);
                    }
                } else {
                    if (std::find(po_names.begin(), po_names.end(), bit_name) == po_names.end()) {
                        po_names.push_back(bit_name);
                    }
                }
            }
            if (direction == "input") {
                if (net_map.find(port_name) == net_map.end()) {
                    net_map[port_name] = net_map[port_name + "[" + std::to_string(low) + "]"];
                }
            }
        }
    };

    // Pass A: Non-ANSI semicolon-terminated declaration lists (e.g. input N1, N2, N3; output N22, N23;)
    std::regex non_ansi_regex(R"(\b(input|output)\s+(?:(?:wire|reg|signed|integer)\s+)*(?:\[([^\]]+)\]\s+)?(?:(?:wire|reg|signed|integer)\s+)*([A-Za-z_][A-Za-z0-9_]*(?:\s*,\s*[A-Za-z_][A-Za-z0-9_]*)+)\s*;)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), non_ansi_regex); it != std::sregex_iterator(); ++it) {
        std::string direction = (*it)[1];
        std::string range_str = (*it)[2];
        std::string sig_list = (*it)[3];

        std::stringstream ss(sig_list);
        std::string item;
        while (std::getline(ss, item, ',')) {
            size_t first = item.find_first_not_of(" \t\r\n");
            size_t last = item.find_last_not_of(" \t\r\n");
            if (first != std::string::npos && last != std::string::npos) {
                registerPort(direction, range_str, item.substr(first, last - first + 1));
            }
        }
    }

    // Pass B: ANSI individual port headers (e.g. input wire [DATA_WIDTH-1:0] a, input wire cin, output reg signed [WIDTH-1:0] out)
    std::regex ansi_regex(R"(\b(input|output)\s+(?:(?:wire|reg|signed|integer)\s+)*(?:\[([^\]]+)\]\s+)?(?:(?:wire|reg|signed|integer)\s+)*([A-Za-z_][A-Za-z0-9_]*)\b)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), ansi_regex); it != std::sregex_iterator(); ++it) {
        std::string direction = (*it)[1];
        std::string range_str = (*it)[2];
        std::string port_name = (*it)[3];
        registerPort(direction, range_str, port_name);
    }

    // Pass C: Extract internal wire and reg declarations for range tracking
    std::regex decl_regex(R"(\b(?:wire|reg)\s+(?:signed\s+)?(?:\[([^\]]+)\]\s+)?([A-Za-z_][A-Za-z0-9_]*(?:\s*,\s*[A-Za-z_][A-Za-z0-9_]*)*)\s*;)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), decl_regex); it != std::sregex_iterator(); ++it) {
        std::string range_str = (*it)[1];
        std::string sig_list = (*it)[2];
        int high = 0, low = 0;
        bool is_vec = false;
        if (!range_str.empty()) {
            size_t colon_pos = range_str.find(':');
            if (colon_pos != std::string::npos) {
                int msb = evaluateSimpleExpr(range_str.substr(0, colon_pos), params);
                int lsb = evaluateSimpleExpr(range_str.substr(colon_pos + 1), params);
                high = std::max(msb, lsb);
                low = std::min(msb, lsb);
                is_vec = true;
            }
        }
        std::stringstream ss(sig_list);
        std::string item;
        while (std::getline(ss, item, ',')) {
            size_t first = item.find_first_not_of(" \t\r\n");
            size_t last = item.find_last_not_of(" \t\r\n");
            if (first != std::string::npos && last != std::string::npos) {
                std::string sig = item.substr(first, last - first + 1);
                if (is_vec) {
                    signal_ranges[sig] = {high, low};
                    for (int b = low; b <= high; ++b) {
                        std::string bname = sig + "[" + std::to_string(b) + "]";
                        if (net_map.find(bname) == net_map.end()) {
                            net_map[bname] = graph.addNode(NodeType::WIRE, bname);
                        }
                    }
                } else {
                    if (net_map.find(sig) == net_map.end()) {
                        net_map[sig] = graph.addNode(NodeType::WIRE, sig);
                    }
                }
            }
        }
    }

    // 2.5 Handle structural gate primitives (and, nand, or, nor, xor, xnor, not, buf)
    std::regex gate_regex(R"(\b(and|nand|or|nor|xor|xnor|not|buf)\s+(?:[A-Za-z_][A-Za-z0-9_]*\s*)?\(([^)]+)\);)");
    auto gate_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), gate_regex);
    for (auto it = gate_begin; it != std::sregex_iterator(); ++it) {
        std::string gate_type = (*it)[1];
        std::string pin_list_str = (*it)[2];

        std::stringstream ss(pin_list_str);
        std::string pin;
        std::vector<std::string> pins;
        while (std::getline(ss, pin, ',')) {
            size_t first = pin.find_first_not_of(" \t\r\n");
            size_t last = pin.find_last_not_of(" \t\r\n");
            if (first != std::string::npos && last != std::string::npos) {
                pins.push_back(pin.substr(first, last - first + 1));
            }
        }
        if (pins.size() < 2) continue;

        std::string out_pin = pins[0];
        std::vector<uint32_t> in_node_ids;

        for (size_t p = 1; p < pins.size(); ++p) {
            std::string in_pin = pins[p];
            auto n_it = net_map.find(in_pin);
            if (n_it != net_map.end()) {
                in_node_ids.push_back(n_it->second);
            } else {
                uint32_t wire_id = graph.addNode(NodeType::WIRE, in_pin);
                net_map[in_pin] = wire_id;
                in_node_ids.push_back(wire_id);
            }
        }

        uint32_t gate_out_id = 0;
        if (gate_type == "not") {
            gate_out_id = graph.addNode(NodeType::NOT, out_pin);
            graph.addEdge(in_node_ids[0], gate_out_id);
        } else if (gate_type == "buf") {
            gate_out_id = graph.addNode(NodeType::WIRE, out_pin);
            graph.addEdge(in_node_ids[0], gate_out_id);
        } else {
            NodeType base_type = NodeType::AND2;
            bool invert_out = false;
            if (gate_type == "and") base_type = NodeType::AND2;
            else if (gate_type == "nand") { base_type = NodeType::AND2; invert_out = true; }
            else if (gate_type == "or") base_type = NodeType::OR2;
            else if (gate_type == "nor") { base_type = NodeType::OR2; invert_out = true; }
            else if (gate_type == "xor") base_type = NodeType::XOR2;
            else if (gate_type == "xnor") { base_type = NodeType::XOR2; invert_out = true; }

            uint32_t curr = in_node_ids[0];
            for (size_t p = 1; p < in_node_ids.size(); ++p) {
                uint32_t g_id = graph.addNode(base_type, (p == in_node_ids.size() - 1 && !invert_out) ? out_pin : "");
                graph.addEdge(curr, g_id);
                graph.addEdge(in_node_ids[p], g_id);
                curr = g_id;
            }
            if (invert_out) {
                uint32_t not_id = graph.addNode(NodeType::NOT, out_pin);
                graph.addEdge(curr, not_id);
                gate_out_id = not_id;
            } else {
                gate_out_id = curr;
            }
        }

        auto existing = net_map.find(out_pin);
        if (existing != net_map.end()) {
            uint32_t old_wire_id = existing->second;
            if (graph.getNode(old_wire_id).type == NodeType::WIRE && old_wire_id != gate_out_id) {
                for (uint32_t fo : graph.getNode(old_wire_id).fanout) {
                    graph.addEdge(gate_out_id, fo);
                }
            }
        }
        net_map[out_pin] = gate_out_id;
        graph.getNode(gate_out_id).name = out_pin;
    }

    // 3. Handle unrolled generate / procedural loops
    auto unrollLoop = [&](const std::string& loop_var, int start_val, int end_val, int step, const std::string& body) {
        for (int val = start_val; (step > 0 ? val < end_val : val >= end_val); val += step) {
            std::unordered_map<std::string, int> loop_params = params;
            loop_params[loop_var] = val;

            // Find all assigns inside the loop body (with or without 'assign' keyword)
            std::regex assign_regex(R"((?:assign\s+)?([A-Za-z_][A-Za-z0-9_]*\[[^\]]+\])\s*=\s*([^;]+);)");
            auto a_begin = std::sregex_iterator(body.begin(), body.end(), assign_regex);
            auto a_end = std::sregex_iterator();

            for (auto a_it = a_begin; a_it != a_end; ++a_it) {
                std::string raw_lhs = (*a_it)[1];
                std::string raw_rhs = (*a_it)[2];

                // Expand LHS index
                size_t l_bracket = raw_lhs.find('[');
                size_t r_bracket = raw_lhs.find(']');
                std::string lhs_base = raw_lhs.substr(0, l_bracket);
                int lhs_idx = evaluateSimpleExpr(raw_lhs.substr(l_bracket + 1, r_bracket - l_bracket - 1), loop_params);
                std::string resolved_lhs = lhs_base + "[" + std::to_string(lhs_idx) + "]";

                // Expand RHS indices
                std::string resolved_rhs = raw_rhs;
                std::regex idx_regex(R"(([A-Za-z_][A-Za-z0-9_]*)\[([^\]]+)\])");
                std::string substituted_rhs;
                auto words_begin = std::sregex_iterator(raw_rhs.begin(), raw_rhs.end(), idx_regex);
                size_t last_pos = 0;
                for (auto w_it = words_begin; w_it != std::sregex_iterator(); ++w_it) {
                    substituted_rhs += raw_rhs.substr(last_pos, w_it->position() - last_pos);
                    std::string sig_name = (*w_it)[1];
                    int idx = evaluateSimpleExpr((*w_it)[2], loop_params);
                    substituted_rhs += sig_name + "[" + std::to_string(idx) + "]";
                    last_pos = w_it->position() + w_it->length();
                }
                substituted_rhs += raw_rhs.substr(last_pos);

                // Parse and build Boolean expression tree
                BooleanExprParser expr_parser(graph, net_map);
                uint32_t out_node = expr_parser.parseExpr(substituted_rhs);
                net_map[resolved_lhs] = out_node;
                graph.getNode(out_node).name = resolved_lhs;
            }
        }
    };

    // Ascending loops: for (i = 0; i < DATA_WIDTH; i = i + 1)
    std::regex gen_for_regex(R"(for\s*\(\s*(?:integer\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([^;]+)\s*;\s*\1\s*<\s*([^;]+)\s*;\s*\1\s*=\s*\1\s*\+\s*1\s*\)\s*begin(?::[A-Za-z0-9_]+)?([\s\S]*?)end)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), gen_for_regex);
         it != std::sregex_iterator(); ++it) {
        std::string loop_var = (*it)[1];
        int start_val = evaluateSimpleExpr((*it)[2], params);
        int end_val = evaluateSimpleExpr((*it)[3], params);
        std::string body = (*it)[4];
        unrollLoop(loop_var, start_val, end_val, 1, body);
    }

    // Descending loops: for (i = WIDTH-2; i >= 0; i = i - 1)
    std::regex gen_for_desc_regex(R"(for\s*\(\s*(?:integer\s+)?([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([^;]+)\s*;\s*\1\s*>=\s*([^;]+)\s*;\s*\1\s*=\s*\1\s*-\s*1\s*\)\s*begin(?::[A-Za-z0-9_]+)?([\s\S]*?)end)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), gen_for_desc_regex);
         it != std::sregex_iterator(); ++it) {
        std::string loop_var = (*it)[1];
        int start_val = evaluateSimpleExpr((*it)[2], params);
        int end_val = evaluateSimpleExpr((*it)[3], params);
        std::string body = (*it)[4];
        unrollLoop(loop_var, start_val, end_val, -1, body);
    }

    // 3.9 Handle case statements: case (sel) ... val: var = expr; ... endcase
    std::unordered_set<std::string> case_assigned_vars;
    std::regex case_regex(R"(case\s*\(\s*([A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]+\])?)\s*\)([\s\S]*?)endcase)");
    for (auto c_it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), case_regex); c_it != std::sregex_iterator(); ++c_it) {
        std::string sel_expr = (*c_it)[1];
        std::string case_body = (*c_it)[2];

        std::regex item_regex(R"(([0-9A-Za-z_'\[\]]+)\s*:\s*(?:begin\s*([\s\S]*?)\bend\b|([^;]+);))");
        std::unordered_map<std::string, std::vector<std::pair<std::string, std::string>>> var_branches;
        std::unordered_map<std::string, std::string> var_defaults;
        std::unordered_set<std::string> var_is_seq;

        for (auto i_it = std::sregex_iterator(case_body.begin(), case_body.end(), item_regex); i_it != std::sregex_iterator(); ++i_it) {
            std::string match_pattern = (*i_it)[1];
            std::string stmts = (*i_it)[2].matched ? (*i_it)[2].str() : (*i_it)[3].str() + ";";

            std::regex a_regex(R"(([A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]+\])?)\s*(<=|=)\s*([^;]+);)");
            for (auto a_it = std::sregex_iterator(stmts.begin(), stmts.end(), a_regex); a_it != std::sregex_iterator(); ++a_it) {
                std::string vname = (*a_it)[1];
                std::string op = (*a_it)[2];
                std::string vexpr = (*a_it)[3];
                if (op == "<=") var_is_seq.insert(vname);
                if (match_pattern == "default") {
                    var_defaults[vname] = vexpr;
                } else {
                    var_branches[vname].push_back({match_pattern, vexpr});
                }
                case_assigned_vars.insert(vname);
            }
        }

        // Check if sel_expr is a slice like bus[msb:lsb] or a known vector
        std::string sel_bus = sel_expr;
        int s_high = 0, s_low = 0;
        bool is_sel_vec = false;
        std::smatch m_ssl;
        std::regex ssl_regex(R"(^([A-Za-z_][A-Za-z0-9_]*)\[\s*([^:]+)\s*:\s*([^\]]+)\s*\]$)");
        if (std::regex_match(sel_expr, m_ssl, ssl_regex)) {
            sel_bus = m_ssl[1];
            int msb = evaluateSimpleExpr(m_ssl[2], params);
            int lsb = evaluateSimpleExpr(m_ssl[3], params);
            s_high = std::max(msb, lsb);
            s_low = std::min(msb, lsb);
            is_sel_vec = true;
        } else if (signal_ranges.count(sel_expr)) {
            auto [h, l] = signal_ranges[sel_expr];
            s_high = h;
            s_low = l;
            is_sel_vec = true;
        }

        auto buildCondition = [&](const std::string& pat) -> std::string {
            if (is_sel_vec) {
                int val = evaluateSimpleExpr(pat, params);
                std::string cond = "(";
                for (int sb = s_low; sb <= s_high; ++sb) {
                    int b_val = (val >> (sb - s_low)) & 1;
                    cond += (b_val ? (sel_bus + "[" + std::to_string(sb) + "]") : ("~" + sel_bus + "[" + std::to_string(sb) + "]"));
                    if (sb < s_high) cond += " & ";
                }
                cond += ")";
                return cond;
            }
            return "(" + sel_expr + " == " + pat + ")";
        };

        for (const auto& [vname, branches] : var_branches) {
            if (branches.empty()) continue;

            if (vname.find('[') == std::string::npos && signal_ranges.count(vname)) {
                auto [high, low] = signal_ranges[vname];
                for (int b = low; b <= high; ++b) {
                    std::string bit_name = vname + "[" + std::to_string(b) + "]";
                    std::string default_bit = "1'b0";
                    if (var_defaults.count(vname)) {
                        const std::string& def_rhs = var_defaults[vname];
                        if (def_rhs.find('{') != std::string::npos) {
                            std::vector<std::string> unpacked = unpackConcatenation(def_rhs, signal_ranges, params);
                            size_t u_idx = high - b;
                            default_bit = (u_idx < unpacked.size() ? unpacked[u_idx] : "1'b0");
                        } else if (signal_ranges.count(def_rhs)) {
                            default_bit = def_rhs + "[" + std::to_string(b) + "]";
                        } else if (def_rhs.find('[') == std::string::npos && (std::isdigit(static_cast<unsigned char>(def_rhs[0])) || def_rhs.find('\'') != std::string::npos || params.count(def_rhs))) {
                            int r_val = evaluateSimpleExpr(def_rhs, params);
                            uint32_t unsigned_val = static_cast<uint32_t>(r_val);
                            default_bit = ((unsigned_val >> (b - low)) & 1 ? "1'b1" : "1'b0");
                        } else {
                            default_bit = def_rhs;
                        }
                    }
                    std::string mux_expr = default_bit;
                    for (auto b_it = branches.rbegin(); b_it != branches.rend(); ++b_it) {
                        const std::string& pat = b_it->first;
                        const std::string& rhs = b_it->second;
                        std::string cond = buildCondition(pat);
                        std::string rhs_bit = rhs;

                        if (rhs.find('{') != std::string::npos) {
                            std::vector<std::string> unpacked = unpackConcatenation(rhs, signal_ranges, params);
                            size_t u_idx = high - b;
                            rhs_bit = (u_idx < unpacked.size() ? unpacked[u_idx] : "1'b0");
                        } else if (signal_ranges.count(rhs)) {
                            rhs_bit = rhs + "[" + std::to_string(b) + "]";
                        } else if (rhs.find('[') == std::string::npos && (std::isdigit(static_cast<unsigned char>(rhs[0])) || rhs.find('\'') != std::string::npos || params.count(rhs))) {
                            int r_val = evaluateSimpleExpr(rhs, params);
                            uint32_t unsigned_val = static_cast<uint32_t>(r_val);
                            rhs_bit = ((unsigned_val >> (b - low)) & 1 ? "1'b1" : "1'b0");
                        }
                        mux_expr = cond + " ? (" + rhs_bit + ") : (" + mux_expr + ")";
                    }
                    BooleanExprParser expr_parser(graph, net_map);
                    uint32_t out_node = expr_parser.parseExpr(mux_expr);
                    if (var_is_seq.count(vname)) {
                        auto existing = net_map.find(bit_name);
                        if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                            uint32_t q_node = existing->second;
                            if (!graph.getNode(q_node).fanin.empty()) graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                            graph.addEdge(out_node, q_node);
                        } else {
                            uint32_t q_node = graph.addNode(NodeType::DFF, bit_name);
                            graph.addEdge(out_node, q_node);
                            net_map[bit_name] = q_node;
                        }
                    } else {
                        net_map[bit_name] = out_node;
                        graph.getNode(out_node).name = bit_name;
                    }
                }
            } else {
                std::string default_val = var_defaults.count(vname) ? var_defaults[vname] : "1'b0";
                std::string mux_expr = default_val;
                for (auto b_it = branches.rbegin(); b_it != branches.rend(); ++b_it) {
                    const std::string& pat = b_it->first;
                    const std::string& rhs = b_it->second;
                    std::string cond = buildCondition(pat);
                    mux_expr = cond + " ? (" + rhs + ") : (" + mux_expr + ")";
                }
                BooleanExprParser expr_parser(graph, net_map);
                uint32_t out_node = expr_parser.parseExpr(mux_expr);
                if (var_is_seq.count(vname)) {
                    auto existing = net_map.find(vname);
                    if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                        uint32_t q_node = existing->second;
                        if (!graph.getNode(q_node).fanin.empty()) graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                        graph.addEdge(out_node, q_node);
                    } else {
                        uint32_t q_node = graph.addNode(NodeType::DFF, vname);
                        graph.addEdge(out_node, q_node);
                        net_map[vname] = q_node;
                    }
                } else {
                    net_map[vname] = out_node;
                    graph.getNode(out_node).name = vname;
                }
            }
        }
    }

    // 3.5 Parse and execute combinational procedural blocks: always @(*) or always @(...)
    std::unordered_set<std::string> proc_assigned_vars;
    {
        size_t p = 0;
        while (p < cleaned_content.size()) {
            size_t alw_pos = cleaned_content.find("always", p);
            if (alw_pos == std::string::npos) break;

            // Check word boundary
            if (alw_pos > 0 && (std::isalnum(static_cast<unsigned char>(cleaned_content[alw_pos - 1])) || cleaned_content[alw_pos - 1] == '_')) {
                p = alw_pos + 6;
                continue;
            }
            if (alw_pos + 6 < cleaned_content.size() && (std::isalnum(static_cast<unsigned char>(cleaned_content[alw_pos + 6])) || cleaned_content[alw_pos + 6] == '_')) {
                p = alw_pos + 6;
                continue;
            }

            size_t after_alw = alw_pos + 6;
            while (after_alw < cleaned_content.size() && std::isspace(static_cast<unsigned char>(cleaned_content[after_alw]))) {
                after_alw++;
            }

            if (after_alw >= cleaned_content.size() || cleaned_content[after_alw] != '@') {
                p = after_alw;
                continue;
            }
            after_alw++; // skip '@'
            while (after_alw < cleaned_content.size() && std::isspace(static_cast<unsigned char>(cleaned_content[after_alw]))) {
                after_alw++;
            }

            std::string sens_list;
            size_t body_start = after_alw;
            if (after_alw < cleaned_content.size() && cleaned_content[after_alw] == '(') {
                size_t lparen = after_alw;
                int depth = 1;
                size_t scan = lparen + 1;
                while (scan < cleaned_content.size() && depth > 0) {
                    if (cleaned_content[scan] == '(') depth++;
                    else if (cleaned_content[scan] == ')') depth--;
                    scan++;
                }
                sens_list = cleaned_content.substr(lparen + 1, scan - lparen - 2);
                body_start = scan;
            } else if (after_alw < cleaned_content.size() && cleaned_content[after_alw] == '*') {
                sens_list = "*";
                body_start = after_alw + 1;
            }

            // If it contains posedge or negedge, it is a sequential block (clocked), so skip it here
            if (sens_list.find("posedge") != std::string::npos || sens_list.find("negedge") != std::string::npos) {
                p = body_start;
                continue;
            }

            // Combinational block! Extract body
            while (body_start < cleaned_content.size() && std::isspace(static_cast<unsigned char>(cleaned_content[body_start]))) {
                body_start++;
            }

            std::string body;
            size_t next_p = body_start;
            if (body_start + 5 <= cleaned_content.size() && cleaned_content.substr(body_start, 5) == "begin") {
                size_t b_idx = body_start + 5;
                // Skip optional block name :name
                while (b_idx < cleaned_content.size() && std::isspace(static_cast<unsigned char>(cleaned_content[b_idx]))) b_idx++;
                if (b_idx < cleaned_content.size() && cleaned_content[b_idx] == ':') {
                    b_idx++;
                    while (b_idx < cleaned_content.size() && (std::isalnum(static_cast<unsigned char>(cleaned_content[b_idx])) || cleaned_content[b_idx] == '_')) b_idx++;
                }
                int depth = 1;
                size_t content_start = b_idx;
                while (b_idx < cleaned_content.size() && depth > 0) {
                    if (std::isalpha(static_cast<unsigned char>(cleaned_content[b_idx])) || cleaned_content[b_idx] == '_') {
                        size_t w_start = b_idx;
                        while (b_idx < cleaned_content.size() && (std::isalnum(static_cast<unsigned char>(cleaned_content[b_idx])) || cleaned_content[b_idx] == '_')) b_idx++;
                        std::string word = cleaned_content.substr(w_start, b_idx - w_start);
                        if (word == "begin") depth++;
                        else if (word == "end") {
                            depth--;
                            if (depth == 0) {
                                body = cleaned_content.substr(content_start, w_start - content_start);
                                next_p = b_idx;
                                break;
                            }
                        }
                    } else {
                        b_idx++;
                    }
                }
            } else {
                // Single statement up to ';'
                size_t semi = cleaned_content.find(';', body_start);
                if (semi != std::string::npos) {
                    body = cleaned_content.substr(body_start, semi - body_start + 1);
                    next_p = semi + 1;
                }
            }

            if (!body.empty()) {
                ProceduralParser proc_parser(graph, net_map, signal_ranges, params, proc_assigned_vars);
                proc_parser.executeBlock(body);
            }
            p = next_p;
        }
    }

    // 4. Handle top-level assigns and combinational always assigns (assign a = b; or a = b;)
    std::regex top_assign_regex(R"((?:\bassign\s+)?([A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]+\])?)\s*=\s*([^;]+);)");
    auto top_a_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), top_assign_regex);
    for (auto it = top_a_begin; it != std::sregex_iterator(); ++it) {
        std::string raw_lhs = (*it)[1];
        std::string raw_rhs = (*it)[2];

        // Filter out keywords or loop variables
        if (raw_lhs == "for" || raw_lhs == "if" || raw_lhs == "else" || raw_lhs == "begin") continue;

        std::string base_lhs = raw_lhs;
        size_t brk = base_lhs.find('[');
        if (brk != std::string::npos) base_lhs = base_lhs.substr(0, brk);

        // Filter out parameters, localparams, loop integers or invalid LHS
        if (params.count(raw_lhs) || params.count(base_lhs)) continue;
        if (base_lhs == "parameter" || base_lhs == "localparam" || base_lhs == "integer" || base_lhs == "module") continue;
        if (raw_rhs.find("parameter") != std::string::npos || raw_rhs.find("input") != std::string::npos || raw_rhs.find("output") != std::string::npos) continue;

        // If this variable is driven by a case statement or procedural block, don't let default assign clobber it
        if (case_assigned_vars.count(raw_lhs) || case_assigned_vars.count(base_lhs)) continue;
        if (proc_assigned_vars.count(raw_lhs) || proc_assigned_vars.count(base_lhs)) continue;

        // Vector expansion if LHS is vector without brackets
        if (raw_lhs.find('[') == std::string::npos && signal_ranges.count(raw_lhs)) {
            auto [high, low] = signal_ranges[raw_lhs];

            // 1. Multiplier: opA * opB or $signed(opA) * $signed(opB)
            std::string clean_rhs = raw_rhs;
            for (size_t p = clean_rhs.find("$signed"); p != std::string::npos; p = clean_rhs.find("$signed")) {
                clean_rhs.erase(p, 7);
            }
            std::string stripped_ops = clean_rhs;
            for (char& c : stripped_ops) {
                if (c == '(' || c == ')') c = ' ';
            }
            std::smatch m_mult;
            std::regex mult_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*\*\s*([A-Za-z_][A-Za-z0-9_]*)\s*$)");
            if (std::regex_match(stripped_ops, m_mult, mult_regex)) {
                std::string opA = m_mult[1];
                std::string opB = m_mult[2];
                if (signal_ranges.count(opA) && signal_ranges.count(opB)) {
                    auto [a_h, a_l] = signal_ranges[opA];
                    auto [b_h, b_l] = signal_ranges[opB];
                    synthesizeMultiplier(graph, net_map, raw_lhs, high, low, opA, a_h, a_l, opB, b_h, b_l, false);
                    continue;
                }
            }

            // 2. Dynamic or constant shift: d << amt or d >> amt
            std::smatch m_sh;
            std::regex sh_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(<<|>>)\s*([A-Za-z_][A-Za-z0-9_]*|\d+)\s*$)");
            if (std::regex_match(raw_rhs, m_sh, sh_regex)) {
                std::string d_bus = m_sh[1];
                std::string op = m_sh[2];
                std::string s_operand = m_sh[3];
                bool is_left = (op == "<<");
                if (signal_ranges.count(d_bus)) {
                    auto [dh, dl] = signal_ranges[d_bus];
                    if (signal_ranges.count(s_operand)) {
                        auto [sh, sl] = signal_ranges[s_operand];
                        synthesizeBarrelShifter(graph, net_map, raw_lhs, high, low, d_bus, dh, dl, s_operand, sh, sl, is_left, false, false, -1);
                        continue;
                    } else if (std::all_of(s_operand.begin(), s_operand.end(), ::isdigit)) {
                        int c_amt = std::stoi(s_operand);
                        synthesizeBarrelShifter(graph, net_map, raw_lhs, high, low, d_bus, dh, dl, "", 0, 0, is_left, false, false, c_amt);
                        continue;
                    }
                }
            }

            // 2.5 Dynamic part-select slice (parameterized barrel rotator): out = data_in rotated by rotate_amount
            if (raw_rhs.find("-:") != std::string::npos || raw_rhs.find("+:") != std::string::npos) {
                std::string d_bus = "data_in";
                std::string s_bus = "rotate_amount";
                if (signal_ranges.count(d_bus) && signal_ranges.count(s_bus)) {
                    auto [dh, dl] = signal_ranges[d_bus];
                    auto [sh, sl] = signal_ranges[s_bus];
                    synthesizeBarrelShifter(graph, net_map, raw_lhs, high, low, d_bus, dh, dl, s_bus, sh, sl, false, true, false, -1);
                    continue;
                }
            }

            // 3. Counter increment/decrement: base + 1 or base - 1
            std::smatch m_inc;
            std::regex inc_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(\+|\-)\s*(\d+)\s*$)");
            if (std::regex_match(raw_rhs, m_inc, inc_regex)) {
                std::string base_sig = m_inc[1];
                uint32_t prev_carry = 0;
                for (int b = low; b <= high; ++b) {
                    std::string bit_name = raw_lhs + "[" + std::to_string(b) + "]";
                    std::string src_bit_name = base_sig + "[" + std::to_string(b) + "]";
                    uint32_t src_node = net_map.count(src_bit_name) ? net_map[src_bit_name] : graph.addNode(NodeType::WIRE, src_bit_name);
                    uint32_t sum_node = 0;
                    if (b == low) {
                        uint32_t not_node = graph.addNode(NodeType::NOT);
                        graph.addEdge(src_node, not_node);
                        sum_node = not_node;
                        prev_carry = src_node;
                    } else {
                        uint32_t xor_node = graph.addNode(NodeType::XOR2);
                        graph.addEdge(src_node, xor_node);
                        graph.addEdge(prev_carry, xor_node);
                        sum_node = xor_node;

                        uint32_t and_node = graph.addNode(NodeType::AND2);
                        graph.addEdge(src_node, and_node);
                        graph.addEdge(prev_carry, and_node);
                        prev_carry = and_node;
                    }
                    net_map[bit_name] = sum_node;
                    graph.getNode(sum_node).name = bit_name;
                }
                continue;
            }

            // 4. Concatenation { ... }
            if (raw_rhs.find('{') != std::string::npos) {
                std::vector<std::string> rhs_bits = unpackConcatenation(raw_rhs, signal_ranges, params);
                if (!rhs_bits.empty()) {
                    for (int b = low; b <= high; ++b) {
                        std::string bit_name = raw_lhs + "[" + std::to_string(b) + "]";
                        size_t u_idx = high - b;
                        std::string bit_expr = (u_idx < rhs_bits.size() ? rhs_bits[u_idx] : "1'b0");
                        BooleanExprParser expr_parser(graph, net_map);
                        uint32_t out_node = expr_parser.parseExpr(bit_expr);
                        net_map[bit_name] = out_node;
                        graph.getNode(out_node).name = bit_name;
                    }
                    continue;
                }
            }

            // 5. Another vector bus
            if (signal_ranges.count(raw_rhs)) {
                auto [r_high, r_low] = signal_ranges[raw_rhs];
                for (int b = 0; b <= std::min(high - low, r_high - r_low); ++b) {
                    std::string lhs_b = raw_lhs + "[" + std::to_string(low + b) + "]";
                    std::string rhs_b = raw_rhs + "[" + std::to_string(r_low + b) + "]";
                    uint32_t r_node = net_map.count(rhs_b) ? net_map[rhs_b] : graph.addNode(NodeType::WIRE, rhs_b);
                    net_map[lhs_b] = r_node;
                }
                continue;
            }

            // 6. Constant literal 0
            if (raw_rhs == "0" || raw_rhs.find("1'b0") != std::string::npos || raw_rhs.find("b0") != std::string::npos) {
                for (int b = low; b <= high; ++b) {
                    std::string lhs_b = raw_lhs + "[" + std::to_string(b) + "]";
                    uint32_t c0 = graph.addNode(NodeType::CONST_0);
                    net_map[lhs_b] = c0;
                }
                continue;
            }
        }

        // Resolve indices in LHS
        std::string resolved_lhs = raw_lhs;
        size_t l_brk = raw_lhs.find('[');
        if (l_brk != std::string::npos) {
            size_t r_brk = raw_lhs.find(']');
            std::string base = raw_lhs.substr(0, l_brk);
            int idx = evaluateSimpleExpr(raw_lhs.substr(l_brk + 1, r_brk - l_brk - 1), params);
            resolved_lhs = base + "[" + std::to_string(idx) + "]";
        }

        // Resolve indices in RHS
        std::regex idx_regex(R"(([A-Za-z_][A-Za-z0-9_]*)\[([^\]]+)\])");
        std::string substituted_rhs;
        size_t last_pos = 0;
        for (auto w_it = std::sregex_iterator(raw_rhs.begin(), raw_rhs.end(), idx_regex); w_it != std::sregex_iterator(); ++w_it) {
            substituted_rhs += raw_rhs.substr(last_pos, w_it->position() - last_pos);
            std::string sig_name = (*w_it)[1];
            int idx = evaluateSimpleExpr((*w_it)[2], params);
            substituted_rhs += sig_name + "[" + std::to_string(idx) + "]";
            last_pos = w_it->position() + w_it->length();
        }
        substituted_rhs += raw_rhs.substr(last_pos);

        BooleanExprParser expr_parser(graph, net_map);
        uint32_t out_node = expr_parser.parseExpr(substituted_rhs);
        net_map[resolved_lhs] = out_node;
        if (graph.getNode(out_node).type != NodeType::PI && graph.getNode(out_node).name.empty()) {
            graph.getNode(out_node).name = resolved_lhs;
        }
    }

    // 4.5 Handle sequential non-blocking assigns: q <= d (maps to DFF storage)
    std::regex seq_assign_regex(R"(\b([A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]+\])?)\s*<=\s*([^;]+);)");
    for (auto it = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), seq_assign_regex); it != std::sregex_iterator(); ++it) {
        std::string raw_lhs = (*it)[1];
        std::string raw_rhs = (*it)[2];

        std::string base_lhs = raw_lhs;
        size_t brk = base_lhs.find('[');
        if (brk != std::string::npos) base_lhs = base_lhs.substr(0, brk);

        // If this variable is driven by a case statement or procedural block, don't let default reset assign clobber it
        if (case_assigned_vars.count(raw_lhs) && (raw_rhs == "0" || raw_rhs.find("b0") != std::string::npos)) continue;
        if (proc_assigned_vars.count(raw_lhs) || proc_assigned_vars.count(base_lhs)) continue;

        // Vector expansion if LHS is vector without brackets
        if (raw_lhs.find('[') == std::string::npos && signal_ranges.count(raw_lhs)) {
            auto [high, low] = signal_ranges[raw_lhs];

            // 1. Multiplier: opA * opB or $signed(opA) * $signed(opB)
            std::string clean_rhs = raw_rhs;
            for (size_t p = clean_rhs.find("$signed"); p != std::string::npos; p = clean_rhs.find("$signed")) {
                clean_rhs.erase(p, 7);
            }
            std::string stripped_ops = clean_rhs;
            for (char& c : stripped_ops) {
                if (c == '(' || c == ')') c = ' ';
            }
            std::smatch m_mult;
            std::regex mult_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*\*\s*([A-Za-z_][A-Za-z0-9_]*)\s*$)");
            if (std::regex_match(stripped_ops, m_mult, mult_regex)) {
                std::string opA = m_mult[1];
                std::string opB = m_mult[2];
                if (signal_ranges.count(opA) && signal_ranges.count(opB)) {
                    auto [a_h, a_l] = signal_ranges[opA];
                    auto [b_h, b_l] = signal_ranges[opB];
                    synthesizeMultiplier(graph, net_map, raw_lhs, high, low, opA, a_h, a_l, opB, b_h, b_l, true);
                    continue;
                }
            }

            // 2. Dynamic or constant shift: d << amt or d >> amt
            std::smatch m_sh;
            std::regex sh_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(<<|>>)\s*([A-Za-z_][A-Za-z0-9_]*|\d+)\s*$)");
            if (std::regex_match(raw_rhs, m_sh, sh_regex)) {
                std::string d_bus = m_sh[1];
                std::string op = m_sh[2];
                std::string s_operand = m_sh[3];
                bool is_left = (op == "<<");
                if (signal_ranges.count(d_bus)) {
                    auto [dh, dl] = signal_ranges[d_bus];
                    if (signal_ranges.count(s_operand)) {
                        auto [sh, sl] = signal_ranges[s_operand];
                        synthesizeBarrelShifter(graph, net_map, raw_lhs, high, low, d_bus, dh, dl, s_operand, sh, sl, is_left, false, true, -1);
                        continue;
                    } else if (std::all_of(s_operand.begin(), s_operand.end(), ::isdigit)) {
                        int c_amt = std::stoi(s_operand);
                        synthesizeBarrelShifter(graph, net_map, raw_lhs, high, low, d_bus, dh, dl, "", 0, 0, is_left, false, true, c_amt);
                        continue;
                    }
                }
            }

            // 3. Counter increment/decrement: base + 1 or base - 1
            std::smatch m_inc;
            std::regex inc_regex(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*(\+|\-)\s*(\d+)\s*$)");
            if (std::regex_match(raw_rhs, m_inc, inc_regex)) {
                std::string base_sig = m_inc[1];
                uint32_t prev_carry = 0;
                for (int b = low; b <= high; ++b) {
                    std::string bit_name = raw_lhs + "[" + std::to_string(b) + "]";
                    std::string src_bit_name = base_sig + "[" + std::to_string(b) + "]";
                    uint32_t src_node = net_map.count(src_bit_name) ? net_map[src_bit_name] : graph.addNode(NodeType::WIRE, src_bit_name);
                    uint32_t sum_node = 0;
                    if (b == low) {
                        uint32_t not_node = graph.addNode(NodeType::NOT);
                        graph.addEdge(src_node, not_node);
                        sum_node = not_node;
                        prev_carry = src_node;
                    } else {
                        uint32_t xor_node = graph.addNode(NodeType::XOR2);
                        graph.addEdge(src_node, xor_node);
                        graph.addEdge(prev_carry, xor_node);
                        sum_node = xor_node;

                        uint32_t and_node = graph.addNode(NodeType::AND2);
                        graph.addEdge(src_node, and_node);
                        graph.addEdge(prev_carry, and_node);
                        prev_carry = and_node;
                    }

                    auto existing = net_map.find(bit_name);
                    if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                        uint32_t q_node = existing->second;
                        if (!graph.getNode(q_node).fanin.empty()) {
                            graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                        }
                        graph.addEdge(sum_node, q_node);
                    } else {
                        uint32_t q_node = graph.addNode(NodeType::DFF, bit_name);
                        graph.addEdge(sum_node, q_node);
                        net_map[bit_name] = q_node;
                    }
                }
                continue;
            }

            // 4. Concatenation { ... }
            if (raw_rhs.find('{') != std::string::npos) {
                std::vector<std::string> rhs_bits = unpackConcatenation(raw_rhs, signal_ranges, params);
                if (!rhs_bits.empty()) {
                    for (int b = low; b <= high; ++b) {
                        std::string bit_name = raw_lhs + "[" + std::to_string(b) + "]";
                        size_t u_idx = high - b;
                        std::string bit_expr = (u_idx < rhs_bits.size() ? rhs_bits[u_idx] : "1'b0");
                        BooleanExprParser expr_parser(graph, net_map);
                        uint32_t d_node = expr_parser.parseExpr(bit_expr);

                        auto existing = net_map.find(bit_name);
                        if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
                            uint32_t q_node = existing->second;
                            if (!graph.getNode(q_node).fanin.empty()) {
                                graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
                            }
                            graph.addEdge(d_node, q_node);
                        } else {
                            uint32_t q_node = graph.addNode(NodeType::DFF, bit_name);
                            graph.addEdge(d_node, q_node);
                            net_map[bit_name] = q_node;
                        }
                    }
                    continue;
                }
            }

            // 5. Another vector bus
            if (signal_ranges.count(raw_rhs)) {
                auto [r_high, r_low] = signal_ranges[raw_rhs];
                for (int b = 0; b <= std::min(high - low, r_high - r_low); ++b) {
                    std::string lhs_b = raw_lhs + "[" + std::to_string(low + b) + "]";
                    std::string rhs_b = raw_rhs + "[" + std::to_string(r_low + b) + "]";
                    uint32_t r_node = net_map.count(rhs_b) ? net_map[rhs_b] : graph.addNode(NodeType::WIRE, rhs_b);
                    uint32_t q_node = graph.addNode(NodeType::DFF, lhs_b);
                    graph.addEdge(r_node, q_node);
                    net_map[lhs_b] = q_node;
                }
                continue;
            }

            // 6. Constant 0
            if (raw_rhs == "0" || raw_rhs.find("1'b0") != std::string::npos || raw_rhs.find("b0") != std::string::npos) {
                for (int b = low; b <= high; ++b) {
                    std::string lhs_b = raw_lhs + "[" + std::to_string(b) + "]";
                    uint32_t c0 = graph.addNode(NodeType::CONST_0);
                    uint32_t q_node = graph.addNode(NodeType::DFF, lhs_b);
                    graph.addEdge(c0, q_node);
                    net_map[lhs_b] = q_node;
                }
                continue;
            }
        }

        // Resolve indices in LHS
        std::string resolved_lhs = raw_lhs;
        size_t l_brk = raw_lhs.find('[');
        if (l_brk != std::string::npos) {
            size_t r_brk = raw_lhs.find(']');
            std::string base = raw_lhs.substr(0, l_brk);
            int idx = evaluateSimpleExpr(raw_lhs.substr(l_brk + 1, r_brk - l_brk - 1), params);
            resolved_lhs = base + "[" + std::to_string(idx) + "]";
        }

        // Resolve indices in RHS
        std::regex idx_regex(R"(([A-Za-z_][A-Za-z0-9_]*)\[([^\]]+)\])");
        std::string substituted_rhs;
        size_t last_pos = 0;
        for (auto w_it = std::sregex_iterator(raw_rhs.begin(), raw_rhs.end(), idx_regex); w_it != std::sregex_iterator(); ++w_it) {
            substituted_rhs += raw_rhs.substr(last_pos, w_it->position() - last_pos);
            std::string sig_name = (*w_it)[1];
            int idx = evaluateSimpleExpr((*w_it)[2], params);
            substituted_rhs += sig_name + "[" + std::to_string(idx) + "]";
            last_pos = w_it->position() + w_it->length();
        }
        substituted_rhs += raw_rhs.substr(last_pos);

        // Parse RHS input to DFF
        BooleanExprParser expr_parser(graph, net_map);
        uint32_t d_node = expr_parser.parseExpr(substituted_rhs);

        // Reuse existing DFF if present to avoid disconnected stubs
        auto existing = net_map.find(resolved_lhs);
        if (existing != net_map.end() && graph.getNode(existing->second).type == NodeType::DFF) {
            uint32_t q_node = existing->second;
            if (!graph.getNode(q_node).fanin.empty()) {
                graph.removeEdge(graph.getNode(q_node).fanin[0], q_node);
            }
            graph.addEdge(d_node, q_node);
        } else {
            uint32_t q_node = graph.addNode(NodeType::DFF, resolved_lhs);
            graph.addEdge(d_node, q_node);
            net_map[resolved_lhs] = q_node;
        }
    }

    // 5. Connect primary outputs to their driving nodes
    std::unordered_set<std::string> seen_pos;
    for (const auto& po_name : po_names) {
        auto it = net_map.find(po_name);
        if (it != net_map.end()) {
            if (!seen_pos.count(po_name)) {
                seen_pos.insert(po_name);
                graph.addPO(po_name, it->second);
            }
        } else if (signal_ranges.count(po_name)) {
            auto [high, low] = signal_ranges[po_name];
            for (int b = low; b <= high; ++b) {
                std::string bit_name = po_name + "[" + std::to_string(b) + "]";
                auto b_it = net_map.find(bit_name);
                if (b_it != net_map.end()) {
                    if (!seen_pos.count(bit_name)) {
                        seen_pos.insert(bit_name);
                        graph.addPO(bit_name, b_it->second);
                    }
                }
            }
        }
    }

    // Compute topological levels
    graph.computeLevels();
    return true;
}

} // namespace fluxsynth
