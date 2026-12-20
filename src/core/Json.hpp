#pragma once
// Minimal, dependency-free JSON DOM + parser.
// Replaces the `tileson` dependency the original project referenced but never shipped.
// Supports the full JSON grammar (objects, arrays, strings with escapes, numbers,
// true/false/null). Object member order is preserved.

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bzr::json {

class Value {
public:
    enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

    Value() = default;
    explicit Value(bool b) : m_type(Type::Bool), m_bool(b) {}
    explicit Value(double d) : m_type(Type::Number), m_number(d) {}
    explicit Value(std::string s) : m_type(Type::String), m_string(std::move(s)) {}

    static Value makeArray() { Value v; v.m_type = Type::Array; return v; }
    static Value makeObject() { Value v; v.m_type = Type::Object; return v; }

    [[nodiscard]] Type type() const { return m_type; }
    [[nodiscard]] bool isNull() const { return m_type == Type::Null; }
    [[nodiscard]] bool isBool() const { return m_type == Type::Bool; }
    [[nodiscard]] bool isNumber() const { return m_type == Type::Number; }
    [[nodiscard]] bool isString() const { return m_type == Type::String; }
    [[nodiscard]] bool isArray() const { return m_type == Type::Array; }
    [[nodiscard]] bool isObject() const { return m_type == Type::Object; }

    [[nodiscard]] bool asBool(bool fallback = false) const { return isBool() ? m_bool : fallback; }
    [[nodiscard]] double asNumber(double fallback = 0.0) const { return isNumber() ? m_number : fallback; }
    [[nodiscard]] float asFloat(float fallback = 0.f) const { return isNumber() ? static_cast<float>(m_number) : fallback; }
    [[nodiscard]] int asInt(int fallback = 0) const { return isNumber() ? static_cast<int>(m_number) : fallback; }
    [[nodiscard]] std::int64_t asInt64(std::int64_t fallback = 0) const {
        return isNumber() ? static_cast<std::int64_t>(m_number) : fallback;
    }
    [[nodiscard]] const std::string& asString() const;
    [[nodiscard]] std::string asString(const std::string& fallback) const { return isString() ? m_string : fallback; }

    // Arrays
    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] const Value& operator[](std::size_t index) const;
    [[nodiscard]] const std::vector<Value>& items() const { return m_array; }
    void push(Value v) { m_array.push_back(std::move(v)); }

    // Objects
    [[nodiscard]] bool has(std::string_view key) const;
    [[nodiscard]] const Value& operator[](std::string_view key) const;  // Null value if missing
    [[nodiscard]] const std::vector<std::pair<std::string, Value>>& members() const { return m_object; }
    void set(std::string key, Value v);

    // Serialisation (compact or indented)
    [[nodiscard]] std::string dump(int indent = -1) const;

private:
    void dumpTo(std::string& out, int indent, int depth) const;

    Type m_type = Type::Null;
    bool m_bool = false;
    double m_number = 0.0;
    std::string m_string;
    std::vector<Value> m_array;
    std::vector<std::pair<std::string, Value>> m_object;
};

struct ParseResult {
    Value value;
    bool ok = false;
    std::string error;  // "line:col: message" on failure
};

[[nodiscard]] ParseResult parse(std::string_view text);
[[nodiscard]] ParseResult parseFile(const std::string& path);

}  // namespace bzr::json
