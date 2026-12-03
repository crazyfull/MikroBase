#ifndef MIKROBASE_DATABASEVALUE_H
#define MIKROBASE_DATABASEVALUE_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>

namespace mikrobase {

// One SQL value (a bound parameter or a result cell): NULL, integer, real or text.
class DatabaseValue
{
public:
    enum class Kind { Null, Integer, Real, Text };

    DatabaseValue() = default;
    DatabaseValue(std::nullptr_t) {}
    DatabaseValue(bool value) : m_value(static_cast<int64_t>(value ? 1 : 0)) {}
    DatabaseValue(double value) : m_value(value) {}
    DatabaseValue(const char *value) : m_value(std::string(value ? value : "")) {}
    DatabaseValue(std::string value) : m_value(std::move(value)) {}

    template <typename T, std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>, int> = 0>
    DatabaseValue(T value) : m_value(static_cast<int64_t>(value)) {}

    Kind GetKind() const { return static_cast<Kind>(m_value.index()); }
    bool IsNull() const { return GetKind() == Kind::Null; }

    // Conversions: a value of another kind is converted (text "42" -> 42, 3.9 -> 3, NULL -> 0 / "").
    int64_t AsInt64() const;
    double AsDouble() const;
    std::string AsString() const;
    bool AsBool() const { return AsInt64() != 0; }

private:
    std::variant<std::monostate, int64_t, double, std::string> m_value;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASEVALUE_H
