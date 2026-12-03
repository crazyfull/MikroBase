#include "DatabaseValue.h"

#include <cstdio>
#include <cstdlib>

namespace mikrobase {

int64_t DatabaseValue::AsInt64() const
{
    switch (GetKind()) {
    case Kind::Integer: return std::get<int64_t>(m_value);
    case Kind::Real:    return static_cast<int64_t>(std::get<double>(m_value));
    case Kind::Text:    return std::strtoll(std::get<std::string>(m_value).c_str(), nullptr, 10);
    default:            return 0;
    }
}

double DatabaseValue::AsDouble() const
{
    switch (GetKind()) {
    case Kind::Integer: return static_cast<double>(std::get<int64_t>(m_value));
    case Kind::Real:    return std::get<double>(m_value);
    case Kind::Text:    return std::strtod(std::get<std::string>(m_value).c_str(), nullptr);
    default:            return 0.0;
    }
}

std::string DatabaseValue::AsString() const
{
    switch (GetKind()) {
    case Kind::Integer: return std::to_string(std::get<int64_t>(m_value));
    case Kind::Real: {
        char buffer[40];
        std::snprintf(buffer, sizeof(buffer), "%.17g", std::get<double>(m_value));
        return buffer;
    }
    case Kind::Text:    return std::get<std::string>(m_value);
    default:            return std::string();
    }
}

} // namespace mikrobase
