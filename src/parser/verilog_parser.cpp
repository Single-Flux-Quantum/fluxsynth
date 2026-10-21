#include "fluxsynth/verilog_parser.hpp"
#include <fstream>
#include <sstream>
#include <cctype>
#include <algorithm>
#include <regex>
#include <stack>
#include <iostream>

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

// Simple arithmetic expression evaluator for parameters and loop indices (e.g. "DATA_WIDTH-1", "i+1")
int evaluateSimpleExpr(const std::string& expr, const std::unordered_map<std::string, int>& vars) {
    std::string s = expr;
    // Replace variable names with their integer values
    for (const auto& [var_name, val] : vars) {
        size_t pos = 0;
        while ((pos = s.find(var_name, pos)) != std::string::npos) {
            // Check word boundary
            bool left_ok = (pos == 0 || (!std::isalnum(s[pos - 1]) && s[pos - 1] != '_'));
            bool right_ok = (pos + var_name.size() == s.size() || (!std::isalnum(s[pos + var_name.size()]) && s[pos + var_name.size()] != '_'));
            if (left_ok && right_ok) {
                std::string val_str = std::to_string(val);
                s.replace(pos, var_name.size(), val_str);
                pos += val_str.size();
            } else {
                pos += var_name.size();
            }
        }
    }

    // Evaluate simple additions, subtractions, and numbers
    int result = 0;
    int cur_num = 0;
    char last_op = '+';
    bool in_num = false;

    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (std::isdigit(c)) {
            cur_num = cur_num * 10 + (c - '0');
            in_num = true;
        } else if (c == '+' || c == '-') {
            if (in_num) {
                if (last_op == '+') result += cur_num;
                else result -= cur_num;
                cur_num = 0;
                in_num = false;
            }
            last_op = c;
        }
    }
    if (in_num) {
        if (last_op == '+') result += cur_num;
        else result -= cur_num;
    }
    return result;
}

// Expression parser for bit-level Boolean formulas: &, |, ^, ~, ( )
class BooleanExprParser {
public:
    BooleanExprParser(CircuitGraph& graph, const std::unordered_map<std::string, uint32_t>& net_map)
        : graph_(graph), net_map_(net_map) {}

    uint32_t parseExpr(const std::string& expr) {
        tokenize(expr);
        token_idx_ = 0;
        return parseBitwiseOr();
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
            if (std::isspace(c)) {
                if (!cur.empty()) { tokens_.push_back(cur); cur.clear(); }
            } else if (c == '&' || c == '|' || c == '^' || c == '~' || c == '(' || c == ')') {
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
        uint32_t lhs = parsePrimary();
        while (peek() == "&") {
            get();
            uint32_t rhs = parsePrimary();
            uint32_t gate_id = graph_.addNode(NodeType::AND2);
            graph_.addEdge(lhs, gate_id);
            graph_.addEdge(rhs, gate_id);
            lhs = gate_id;
        }
        return lhs;
    }

    uint32_t parsePrimary() {
        if (peek() == "~") {
            get();
            uint32_t inner = parsePrimary();
            uint32_t not_id = graph_.addNode(NodeType::NOT);
            graph_.addEdge(inner, not_id);
            return not_id;
        }
        if (peek() == "(") {
            get();
            uint32_t inner = parseBitwiseOr();
            if (peek() == ")") get();
            return inner;
        }
        std::string token = get();
        auto it = net_map_.find(token);
        if (it != net_map_.end()) {
            return it->second;
        }
        // Handle constant 0 / 1
        if (token == "0" || token == "1'b0") {
            return graph_.addNode(NodeType::CONST_0);
        }
        if (token == "1" || token == "1'b1") {
            return graph_.addNode(NodeType::CONST_1);
        }
        // Unrecognized wire: create node
        return graph_.addNode(NodeType::WIRE, token);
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

    // 1. Extract parameter values if defined in Verilog
    std::regex param_regex(R"(parameter\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([0-9]+))");
    auto p_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), param_regex);
    auto p_end = std::sregex_iterator();
    for (auto it = p_begin; it != p_end; ++it) {
        std::string p_name = (*it)[1];
        if (params.find(p_name) == params.end()) {
            params[p_name] = std::stoi((*it)[2]);
        }
    }

    std::regex port_regex(R"((input|output)\s+(?:wire\s+)?(?:\[([^\]]+)\]\s+)?([A-Za-z_][A-Za-z0-9_]*))");
    auto port_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), port_regex);
    auto port_end = std::sregex_iterator();

    std::vector<std::string> po_names;
    int port_matches = 0;

    for (auto it = port_begin; it != port_end; ++it) {
        port_matches++;
        std::string direction = (*it)[1];
        std::string range_str = (*it)[2];
        std::string port_name = (*it)[3];

        if (range_str.empty()) {
            // Scalar 1-bit port
            if (direction == "input") {
                uint32_t id = graph.addPI(port_name);
                net_map[port_name] = id;
            } else {
                po_names.push_back(port_name);
            }
        } else {
            // Bus port [MSB:LSB]
            size_t colon_pos = range_str.find(':');
            int msb = 0;
            int lsb = 0;
            if (colon_pos != std::string::npos) {
                msb = evaluateSimpleExpr(range_str.substr(0, colon_pos), params);
                lsb = evaluateSimpleExpr(range_str.substr(colon_pos + 1), params);
            }
            int step = (msb >= lsb) ? -1 : 1;
            for (int bit = lsb; (step == 1 ? bit <= msb : bit >= msb); bit += step) {
                std::string bit_name = port_name + "[" + std::to_string(bit) + "]";
                if (direction == "input") {
                    uint32_t id = graph.addPI(bit_name);
                    net_map[bit_name] = id;
                } else {
                    po_names.push_back(bit_name);
                }
            }
        }
    }

    // 3. Handle unrolled generate loops: for (i = 0; i < DATA_WIDTH; i = i + 1) begin ... end
    std::regex gen_for_regex(R"(for\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*([0-9]+)\s*;\s*\1\s*<\s*([^;]+)\s*;\s*\1\s*=\s*\1\s*\+\s*1\s*\)\s*begin(?::[A-Za-z0-9_]+)?([\s\S]*?)end)");
    auto gen_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), gen_for_regex);
    auto gen_end = std::sregex_iterator();

    for (auto it = gen_begin; it != gen_end; ++it) {
        std::string loop_var = (*it)[1];
        int start_val = std::stoi((*it)[2]);
        int end_val = evaluateSimpleExpr((*it)[3], params);
        std::string body = (*it)[4];

        for (int val = start_val; val < end_val; ++val) {
            std::unordered_map<std::string, int> loop_params = params;
            loop_params[loop_var] = val;

            // Find all assigns inside the loop body
            std::regex assign_regex(R"(assign\s+([A-Za-z_][A-Za-z0-9_]*\[[^\]]+\])\s*=\s*([^;]+);)");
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
    }

    // 4. Handle top-level assigns (e.g. assign carries[0] = cin; assign cout = carries[DATA_WIDTH];)
    std::regex top_assign_regex(R"(assign\s+([A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]+\])?)\s*=\s*([^;]+);)");
    auto top_a_begin = std::sregex_iterator(cleaned_content.begin(), cleaned_content.end(), top_assign_regex);
    for (auto it = top_a_begin; it != std::sregex_iterator(); ++it) {
        std::string raw_lhs = (*it)[1];
        std::string raw_rhs = (*it)[2];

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
        graph.getNode(out_node).name = resolved_lhs;
    }

    // 5. Connect primary outputs to their driving nodes
    for (const auto& po_name : po_names) {
        auto it = net_map.find(po_name);
        if (it != net_map.end()) {
            graph.addPO(po_name, it->second);
        }
    }

    // Compute topological levels
    graph.computeLevels();
    return true;
}

} // namespace fluxsynth
