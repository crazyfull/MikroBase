#include "JsonValue.h"

#include <cmath>
#include <cstdio>

namespace mikrobase {

static const JsonValue NullValue;
static const std::string EmptyString;

JsonValue JsonValue::MakeArray()
{
    JsonValue value;
    value.m_type = Type::Array;
    return value;
}

JsonValue JsonValue::MakeObject()
{
    JsonValue value;
    value.m_type = Type::Object;
    return value;
}

bool JsonValue::AsBool(bool fallback) const
{
    if (m_type == Type::Bool)
        return m_int != 0;
    return fallback;
}

int64_t JsonValue::AsInt(int64_t fallback) const
{
    if (m_type == Type::Int)
        return m_int;
    if (m_type == Type::Double && std::isfinite(m_double) && m_double >= -9.2e18 && m_double <= 9.2e18)
        return static_cast<int64_t>(m_double);
    return fallback;
}

double JsonValue::AsDouble(double fallback) const
{
    if (m_type == Type::Double)
        return m_double;
    if (m_type == Type::Int)
        return static_cast<double>(m_int);
    return fallback;
}

const std::string &JsonValue::AsString() const
{
    return m_type == Type::String ? m_string : EmptyString;
}

JsonValue &JsonValue::Push(JsonValue value)
{
    if (m_type != Type::Array) {
        *this = MakeArray();
    }
    m_items.push_back(std::move(value));
    return m_items.back();
}

size_t JsonValue::Size() const
{
    if (m_type == Type::Array)
        return m_items.size();
    if (m_type == Type::Object)
        return m_members.size();
    return 0;
}

const JsonValue &JsonValue::At(size_t index) const
{
    return (m_type == Type::Array && index < m_items.size()) ? m_items[index] : NullValue;
}

JsonValue &JsonValue::Set(const std::string &key, JsonValue value)
{
    if (m_type != Type::Object)
        *this = MakeObject();
    for (auto &member : m_members) {
        if (member.first == key) {
            member.second = std::move(value);
            return member.second;
        }
    }
    m_members.emplace_back(key, std::move(value));
    return m_members.back().second;
}

bool JsonValue::Has(const std::string &key) const
{
    for (const auto &member : m_members) {
        if (member.first == key)
            return true;
    }
    return false;
}

const JsonValue &JsonValue::Get(const std::string &key) const
{
    if (m_type == Type::Object) {
        for (const auto &member : m_members) {
            if (member.first == key)
                return member.second;
        }
    }
    return NullValue;
}

static void DumpString(const std::string &text, std::string &out)
{
    out.push_back('"');
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

void JsonValue::DumpTo(std::string &out) const
{
    switch (m_type) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += m_int ? "true" : "false"; break;
    case Type::Int: out += std::to_string(m_int); break;
    case Type::Double: {
        if (!std::isfinite(m_double)) {
            out += "null";
            break;
        }
        char buffer[40];
        std::snprintf(buffer, sizeof(buffer), "%.15g", m_double);
        out += buffer;
        break;
    }
    case Type::String: DumpString(m_string, out); break;
    case Type::Array: {
        out.push_back('[');
        for (size_t i = 0; i < m_items.size(); ++i) {
            if (i)
                out.push_back(',');
            m_items[i].DumpTo(out);
        }
        out.push_back(']');
        break;
    }
    case Type::Object: {
        out.push_back('{');
        bool first = true;
        for (const auto &member : m_members) {
            if (!first)
                out.push_back(',');
            first = false;
            DumpString(member.first, out);
            out.push_back(':');
            member.second.DumpTo(out);
        }
        out.push_back('}');
        break;
    }
    }
}

std::string JsonValue::Dump() const
{
    std::string out;
    DumpTo(out);
    return out;
}

} // namespace mikrobase
