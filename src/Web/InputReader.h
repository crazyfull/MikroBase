#ifndef MIKROBASE_INPUTREADER_H
#define MIKROBASE_INPUTREADER_H

#include <cstdint>
#include <string>

#include "Json/JsonValue.h"

namespace mikrobase {

// Reads and checks the fields of a JSON request body. The first problem is remembered (Ok() / Error()), so a
// controller reads all its fields and checks once. Strings may not contain control characters.
class InputReader
{
public:
    explicit InputReader(const JsonValue &body) : m_body(body)
    {
        if (!body.IsObject())
            m_error = "A JSON object is required";
    }

    bool Ok() const { return m_error.empty(); }
    const std::string &Error() const { return m_error; }
    bool Has(const std::string &key) const { return m_body.Has(key); }

    // length is counted in bytes
    std::string RequiredString(const std::string &key, size_t minLength, size_t maxLength);
    std::string OptionalString(const std::string &key, const std::string &fallback, size_t maxLength);
    // Text of several lines (a PEM certificate or key): line breaks and tabs are allowed, other control characters are not.
    std::string OptionalMultilineString(const std::string &key, const std::string &fallback, size_t maxLength);
    int64_t OptionalInt(const std::string &key, int64_t fallback, int64_t minimum, int64_t maximum);
    int64_t RequiredInt(const std::string &key, int64_t minimum, int64_t maximum);
    bool OptionalBool(const std::string &key, bool fallback);

private:
    void Fail(const std::string &message)
    {
        if (m_error.empty())
            m_error = message;
    }

    const JsonValue &m_body;
    std::string m_error;
};

} // namespace mikrobase

#endif // MIKROBASE_INPUTREADER_H
