#include "InputReader.h"

namespace mikrobase {

static bool HasControlCharacter(const std::string &text, bool allowLineBreaks = false)
{
    for (unsigned char c : text) {
        if (allowLineBreaks && (c == '\n' || c == '\r' || c == '\t'))
            continue;
        if (c < 0x20 || c == 0x7f)
            return true;
    }
    return false;
}

std::string InputReader::RequiredString(const std::string &key, size_t minLength, size_t maxLength)
{
    const JsonValue &value = m_body.Get(key);
    if (!value.IsString()) {
        Fail("'" + key + "' is required (text)");
        return std::string();
    }
    const std::string &text = value.AsString();
    if (text.size() < minLength || text.size() > maxLength || HasControlCharacter(text)) {
        Fail("'" + key + "' must be " + std::to_string(minLength) + " to " + std::to_string(maxLength) + " characters, without control characters");
        return std::string();
    }
    return text;
}

std::string InputReader::OptionalString(const std::string &key, const std::string &fallback, size_t maxLength)
{
    if (!m_body.Has(key))
        return fallback;
    const JsonValue &value = m_body.Get(key);
    if (!value.IsString() || value.AsString().size() > maxLength || HasControlCharacter(value.AsString())) {
        Fail("'" + key + "' must be text of at most " + std::to_string(maxLength) + " characters, without control characters");
        return fallback;
    }
    return value.AsString();
}

std::string InputReader::OptionalMultilineString(const std::string &key, const std::string &fallback, size_t maxLength)
{
    if (!m_body.Has(key))
        return fallback;
    const JsonValue &value = m_body.Get(key);
    if (!value.IsString() || value.AsString().size() > maxLength || HasControlCharacter(value.AsString(), true)) {
        Fail("'" + key + "' must be text of at most " + std::to_string(maxLength) + " characters, without control characters");
        return fallback;
    }
    return value.AsString();
}

int64_t InputReader::OptionalInt(const std::string &key, int64_t fallback, int64_t minimum, int64_t maximum)
{
    if (!m_body.Has(key))
        return fallback;
    const JsonValue &value = m_body.Get(key);
    if (!value.IsInt() || value.AsInt() < minimum || value.AsInt() > maximum) {
        Fail("'" + key + "' must be a whole number from " + std::to_string(minimum) + " to " + std::to_string(maximum));
        return fallback;
    }
    return value.AsInt();
}

int64_t InputReader::RequiredInt(const std::string &key, int64_t minimum, int64_t maximum)
{
    if (!m_body.Has(key)) {
        Fail("'" + key + "' is required");
        return 0;
    }
    return OptionalInt(key, 0, minimum, maximum);
}

bool InputReader::OptionalBool(const std::string &key, bool fallback)
{
    if (!m_body.Has(key))
        return fallback;
    const JsonValue &value = m_body.Get(key);
    if (!value.IsBool()) {
        Fail("'" + key + "' must be true or false");
        return fallback;
    }
    return value.AsBool();
}

} // namespace mikrobase
