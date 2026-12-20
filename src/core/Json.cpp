#include "core/Json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace bzr::json {

namespace {
const Value kNull;
const std::string kEmpty;

class Parser {
public:
    explicit Parser(std::string_view text) : m_text(text) {}

    ParseResult run() {
        ParseResult result;
        skipWs();
        if (!parseValue(result.value, 0)) {
            result.error = m_error;
            return result;
        }
        skipWs();
        if (m_pos != m_text.size()) {
            fail("unexpected trailing characters");
            result.error = m_error;
            return result;
        }
        result.ok = true;
        return result;
    }

private:
    static constexpr int kMaxDepth = 256;

    bool fail(const char* msg) {
        if (m_error.empty()) {
            std::size_t line = 1, col = 1;
            for (std::size_t i = 0; i < m_pos && i < m_text.size(); ++i) {
                if (m_text[i] == '\n') { ++line; col = 1; } else { ++col; }
            }
            m_error = std::to_string(line) + ":" + std::to_string(col) + ": " + msg;
        }
        return false;
    }

    void skipWs() {
        while (m_pos < m_text.size()) {
            const char c = m_text[m_pos];
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') ++m_pos;
            else break;
        }
    }

    bool consume(char c) {
        if (m_pos < m_text.size() && m_text[m_pos] == c) { ++m_pos; return true; }
        return false;
    }

    bool literal(std::string_view word) {
        if (m_text.substr(m_pos, word.size()) == word) { m_pos += word.size(); return true; }
        return false;
    }

    bool parseValue(Value& out, int depth) {
        if (depth > kMaxDepth) return fail("nesting too deep");
        if (m_pos >= m_text.size()) return fail("unexpected end of input");
        const char c = m_text[m_pos];
        switch (c) {
            case '{': return parseObject(out, depth);
            case '[': return parseArray(out, depth);
            case '"': {
                std::string s;
                if (!parseString(s)) return false;
                out = Value(std::move(s));
                return true;
            }
            case 't': if (literal("true")) { out = Value(true); return true; } return fail("invalid literal");
            case 'f': if (literal("false")) { out = Value(false); return true; } return fail("invalid literal");
            case 'n': if (literal("null")) { out = Value(); return true; } return fail("invalid literal");
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
                return fail("unexpected character");
        }
    }

    bool parseNumber(Value& out) {
        const std::size_t start = m_pos;
        if (consume('-')) {}
        if (m_pos >= m_text.size()) return fail("bad number");
        if (m_text[m_pos] == '0') {
            ++m_pos;
        } else if (m_text[m_pos] >= '1' && m_text[m_pos] <= '9') {
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        } else {
            return fail("bad number");
        }
        if (consume('.')) {
            if (m_pos >= m_text.size() || m_text[m_pos] < '0' || m_text[m_pos] > '9') return fail("bad fraction");
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        }
        if (m_pos < m_text.size() && (m_text[m_pos] == 'e' || m_text[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_text.size() && (m_text[m_pos] == '+' || m_text[m_pos] == '-')) ++m_pos;
            if (m_pos >= m_text.size() || m_text[m_pos] < '0' || m_text[m_pos] > '9') return fail("bad exponent");
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        }
        const std::string token(m_text.substr(start, m_pos - start));
        out = Value(std::strtod(token.c_str(), nullptr));
        return true;
    }

    static void appendUtf8(std::string& s, std::uint32_t cp) {
        if (cp < 0x80) {
            s.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            s.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            s.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(std::uint32_t& out) {
        if (m_pos + 4 > m_text.size()) return fail("bad unicode escape");
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = m_text[m_pos++];
            out <<= 4;
            if (h >= '0' && h <= '9') out |= static_cast<std::uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f') out |= static_cast<std::uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') out |= static_cast<std::uint32_t>(h - 'A' + 10);
            else return fail("bad unicode escape");
        }
        return true;
    }

    bool parseString(std::string& out) {
        if (!consume('"')) return fail("expected string");
        while (true) {
            if (m_pos >= m_text.size()) return fail("unterminated string");
            const char c = m_text[m_pos++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return fail("control character in string");
            if (c != '\\') { out.push_back(c); continue; }
            if (m_pos >= m_text.size()) return fail("unterminated escape");
            const char e = m_text[m_pos++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {  // surrogate pair
                        std::uint32_t lo = 0;
                        if (!(consume('\\') && consume('u') && parseHex4(lo)) || lo < 0xDC00 || lo > 0xDFFF)
                            return fail("bad surrogate pair");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return fail("bad escape");
            }
        }
    }

    bool parseArray(Value& out, int depth) {
        consume('[');
        out = Value::makeArray();
        skipWs();
        if (consume(']')) return true;
        while (true) {
            skipWs();
            Value item;
            if (!parseValue(item, depth + 1)) return false;
            out.push(std::move(item));
            skipWs();
            if (consume(']')) return true;
            if (!consume(',')) return fail("expected ',' or ']'");
        }
    }

    bool parseObject(Value& out, int depth) {
        consume('{');
        out = Value::makeObject();
        skipWs();
        if (consume('}')) return true;
        while (true) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            skipWs();
            if (!consume(':')) return fail("expected ':'");
            skipWs();
            Value item;
            if (!parseValue(item, depth + 1)) return false;
            out.set(std::move(key), std::move(item));
            skipWs();
            if (consume('}')) return true;
            if (!consume(',')) return fail("expected ',' or '}'");
        }
    }

    std::string_view m_text;
    std::size_t m_pos = 0;
    std::string m_error;
};

void escapeTo(std::string& out, const std::string& s) {
    out.push_back('"');
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
}
}  // namespace

const std::string& Value::asString() const { return isString() ? m_string : kEmpty; }

std::size_t Value::size() const {
    if (isArray()) return m_array.size();
    if (isObject()) return m_object.size();
    return 0;
}

const Value& Value::operator[](std::size_t index) const {
    if (!isArray() || index >= m_array.size()) return kNull;
    return m_array[index];
}

bool Value::has(std::string_view key) const {
    if (!isObject()) return false;
    for (const auto& [k, v] : m_object)
        if (k == key) return true;
    return false;
}

const Value& Value::operator[](std::string_view key) const {
    if (!isObject()) return kNull;
    for (const auto& [k, v] : m_object)
        if (k == key) return v;
    return kNull;
}

void Value::set(std::string key, Value v) {
    if (m_type != Type::Object) { *this = makeObject(); }
    for (auto& [k, existing] : m_object) {
        if (k == key) { existing = std::move(v); return; }
    }
    m_object.emplace_back(std::move(key), std::move(v));
}

std::string Value::dump(int indent) const {
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

void Value::dumpTo(std::string& out, int indent, int depth) const {
    const auto newline = [&](int d) {
        if (indent < 0) return;
        out.push_back('\n');
        out.append(static_cast<std::size_t>(indent * d), ' ');
    };
    switch (m_type) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += m_bool ? "true" : "false"; break;
        case Type::Number: {
            if (std::isfinite(m_number) && std::floor(m_number) == m_number && std::fabs(m_number) < 1e15) {
                out += std::to_string(static_cast<long long>(m_number));
            } else if (std::isfinite(m_number)) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.9g", m_number);
                out += buf;
            } else {
                out += "0";
            }
            break;
        }
        case Type::String: escapeTo(out, m_string); break;
        case Type::Array:
            out.push_back('[');
            for (std::size_t i = 0; i < m_array.size(); ++i) {
                if (i) out.push_back(',');
                newline(depth + 1);
                m_array[i].dumpTo(out, indent, depth + 1);
            }
            if (!m_array.empty()) newline(depth);
            out.push_back(']');
            break;
        case Type::Object:
            out.push_back('{');
            for (std::size_t i = 0; i < m_object.size(); ++i) {
                if (i) out.push_back(',');
                newline(depth + 1);
                escapeTo(out, m_object[i].first);
                out += indent >= 0 ? ": " : ":";
                m_object[i].second.dumpTo(out, indent, depth + 1);
            }
            if (!m_object.empty()) newline(depth);
            out.push_back('}');
            break;
    }
}

ParseResult parse(std::string_view text) {
    // Tolerate a UTF-8 BOM (some editors add one).
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3);
    return Parser(text).run();
}

ParseResult parseFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        ParseResult r;
        r.error = "cannot open file: " + path;
        return r;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    ParseResult r = parse(ss.str());
    if (!r.ok) r.error = path + ":" + r.error;
    return r;
}

}  // namespace bzr::json
