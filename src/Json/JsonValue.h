#ifndef MIKROBASE_JSONVALUE_H
#define MIKROBASE_JSONVALUE_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mikrobase {

// A JSON value (null, bool, integer, number, string, array, object). Objects keep the insertion order.
// Reading is forgiving on purpose: Get() of a missing key is null, and the As*() functions return the fallback
// when the value has another type, so request handlers can validate with a few checks.
class JsonValue
{
public:
    enum class Type { Null, Bool, Int, Double, String, Array, Object };

    JsonValue() = default;
    JsonValue(bool value) : m_type(Type::Bool), m_int(value ? 1 : 0) {}
    JsonValue(int value) : m_type(Type::Int), m_int(value) {}
    JsonValue(int64_t value) : m_type(Type::Int), m_int(value) {}
    JsonValue(double value) : m_type(Type::Double), m_double(value) {}
    JsonValue(const char *value) : m_type(Type::String), m_string(value ? value : "") {}
    JsonValue(std::string value) : m_type(Type::String), m_string(std::move(value)) {}

    static JsonValue MakeArray();
    static JsonValue MakeObject();

    Type GetType() const { return m_type; }
    bool IsNull() const { return m_type == Type::Null; }
    bool IsBool() const { return m_type == Type::Bool; }
    bool IsInt() const { return m_type == Type::Int; }
    bool IsNumber() const { return m_type == Type::Int || m_type == Type::Double; }
    bool IsString() const { return m_type == Type::String; }
    bool IsArray() const { return m_type == Type::Array; }
    bool IsObject() const { return m_type == Type::Object; }

    bool AsBool(bool fallback = false) const;
    int64_t AsInt(int64_t fallback = 0) const;
    double AsDouble(double fallback = 0) const;
    const std::string &AsString() const;                 // empty string when it is not a string

    // Array
    JsonValue &Push(JsonValue value);
    size_t Size() const;                                 // array length or object member count
    const JsonValue &At(size_t index) const;             // null when out of range

    // Object
    JsonValue &Set(const std::string &key, JsonValue value);
    bool Has(const std::string &key) const;
    const JsonValue &Get(const std::string &key) const;  // null when missing
    const std::vector<std::pair<std::string, JsonValue>> &Members() const { return m_members; }

    // Compact JSON text, strings escaped (control characters, quotes, backslash; UTF-8 passes through).
    std::string Dump() const;

private:
    void DumpTo(std::string &out) const;

    Type m_type = Type::Null;
    int64_t m_int = 0;
    double m_double = 0;
    std::string m_string;
    std::vector<JsonValue> m_items;
    std::vector<std::pair<std::string, JsonValue>> m_members;
};

} // namespace mikrobase

#endif // MIKROBASE_JSONVALUE_H
