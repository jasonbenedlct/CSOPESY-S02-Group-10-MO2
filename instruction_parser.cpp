#include "emulator.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <sstream>

namespace {
constexpr size_t MAX_CUSTOM_INSTRUCTIONS = 50;

std::string trim(const std::string& value) {
    size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::vector<std::string> splitTop(const std::string& value, char separator) {
    std::vector<std::string> parts;
    std::string current;
    bool quoted = false;
    int depth = 0;
    for (char c : value) {
        if (c == '"') quoted = !quoted;
        if (!quoted) {
            if (c == '[' || c == '(') ++depth;
            else if (c == ']' || c == ')') --depth;
        }
        if (c == separator && !quoted && depth == 0) {
            parts.push_back(current);
            current.clear();
        } else current += c;
    }
    parts.push_back(current);
    return parts;
}

bool parseOperand(const std::string& source, Operand& operand) {
    std::string text = trim(source);
    if (text.empty()) return false;
    if (std::isdigit(static_cast<unsigned char>(text[0]))) {
        char* end;
        errno = 0;
        u64 value = std::strtoull(text.c_str(), &end, 0);
        if (*end || errno) return false;
        operand.isVar = false;
        operand.val = static_cast<uint16_t>(std::min<u64>(value, 65535));
        return true;
    }
    if (!validName(text)) return false;
    operand.isVar = true;
    operand.name = text;
    return true;
}

bool parseAddress(const std::string& source, Ins& instruction) {
    std::string text = trim(source);
    if (text.size() < 3 || text[0] != '0' || (text[1] != 'x' && text[1] != 'X')) return false;
    char* end;
    errno = 0;
    u64 address = std::strtoull(text.c_str(), &end, 16);
    if (*end || errno) return false;
    instruction.addr = address;
    instruction.addrText = text;
    return true;
}

bool parseList(const std::string& source, std::vector<Ins>& out, int depth);

bool parseOne(const std::string& source, std::vector<Ins>& out, int depth) {
    std::string text = trim(source);
    if (text.empty()) return false;
    size_t opEnd = 0;
    while (opEnd < text.size() && !std::isspace(static_cast<unsigned char>(text[opEnd])) && text[opEnd] != '(') ++opEnd;
    std::string op = text.substr(0, opEnd);
    for (char& c : op) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::string rest = trim(text.substr(opEnd));
    Ins instruction;

    if (op == "FOR") {
        if (depth >= 3 || rest.size() < 2 || rest.front() != '(' || rest.back() != ')') return false;
        std::string inner = trim(rest.substr(1, rest.size() - 2));
        if (inner.empty() || inner.front() != '[') return false;
        int brackets = 0;
        bool quoted = false;
        size_t end = std::string::npos;
        for (size_t i = 0; i < inner.size(); ++i) {
            if (inner[i] == '"') quoted = !quoted;
            if (quoted) continue;
            if (inner[i] == '[') ++brackets;
            else if (inner[i] == ']' && --brackets == 0) { end = i; break; }
        }
        if (end == std::string::npos) return false;
        std::string body = inner.substr(1, end - 1);
        std::string tail = trim(inner.substr(end + 1));
        if (tail.empty() || tail.front() != ',') return false;
        Operand repeats;
        if (!parseOperand(tail.substr(1), repeats) || repeats.isVar) return false;
        std::vector<Ins> bodyInstructions;
        if (!parseList(body, bodyInstructions, depth + 1)) return false;
        if (out.size() > MAX_CUSTOM_INSTRUCTIONS ||
            (repeats.val && bodyInstructions.size() > (MAX_CUSTOM_INSTRUCTIONS - out.size()) / repeats.val)) return false;
        for (int i = 0; i < repeats.val; ++i)
            out.insert(out.end(), bodyInstructions.begin(), bodyInstructions.end());
        return true;
    }

    if (op == "PRINT") {
        if (rest.size() < 2 || rest.front() != '(' || rest.back() != ')') return false;
        instruction.op = PRINT;
        for (const std::string& part : splitTop(rest.substr(1, rest.size() - 2), '+')) {
            std::string value = trim(part);
            if (value.empty()) return false;
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                instruction.parts.push_back({true, value.substr(1, value.size() - 2)});
            else if (validName(value)) instruction.parts.push_back({false, value});
            else return false;
        }
        out.push_back(instruction);
        return true;
    }

    std::istringstream words(rest);
    std::vector<std::string> tokens;
    std::string token;
    while (words >> token) tokens.push_back(token);
    if (op == "DECLARE") {
        if (tokens.size() != 2 || !validName(tokens[0])) return false;
        instruction.op = DECLARE; instruction.v = tokens[0];
        if (!parseOperand(tokens[1], instruction.x)) return false;
    } else if (op == "ADD" || op == "SUBTRACT") {
        if (tokens.size() != 3 || !validName(tokens[0])) return false;
        instruction.op = op == "ADD" ? ADD : SUB; instruction.v = tokens[0];
        if (!parseOperand(tokens[1], instruction.x) || !parseOperand(tokens[2], instruction.y)) return false;
    } else if (op == "SLEEP") {
        if (tokens.size() != 1 || !parseOperand(tokens[0], instruction.x) || instruction.x.isVar || instruction.x.val > 255) return false;
        instruction.op = SLEEP;
    } else if (op == "READ") {
        if (tokens.size() != 2 || !validName(tokens[0])) return false;
        instruction.op = READ; instruction.v = tokens[0];
        if (!parseAddress(tokens[1], instruction)) return false;
    } else if (op == "WRITE") {
        if (tokens.size() != 2) return false;
        instruction.op = WRITE;
        if (!parseAddress(tokens[0], instruction) || !parseOperand(tokens[1], instruction.x)) return false;
    } else return false;
    out.push_back(instruction);
    return true;
}

bool parseList(const std::string& source, std::vector<Ins>& out, int depth) {
    std::vector<std::string> parts = splitTop(source, ';');
    while (!parts.empty() && trim(parts.back()).empty()) parts.pop_back();
    if (parts.empty()) return false;
    for (const auto& part : parts) if (!parseOne(part, out, depth)) return false;
    return true;
}
}

bool validName(const std::string& name) {
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name[0]))) return false;
    for (char c : name) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    return true;
}

bool parseInstructionList(const std::string& source, std::vector<Ins>& instructions) {
    instructions.clear();
    std::vector<std::string> top = splitTop(source, ';');
    while (!top.empty() && trim(top.back()).empty()) top.pop_back();
    if (top.empty() || top.size() > MAX_CUSTOM_INSTRUCTIONS || !parseList(source, instructions, 0) ||
        instructions.size() > MAX_CUSTOM_INSTRUCTIONS) {
        instructions.clear();
        return false;
    }
    return true;
}

bool parseMemorySize(const std::string& source, u64& memorySize) {
    char* end;
    errno = 0;
    u64 value = std::strtoull(source.c_str(), &end, 10);
    if (source.empty() || *end || errno || value < 64 || value > 65536 || (value & (value - 1))) return false;
    memorySize = value;
    return true;
}
