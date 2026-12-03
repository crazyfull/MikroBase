#ifndef MIKROBASE_JSONPARSER_H
#define MIKROBASE_JSONPARSER_H

#include <string>

#include "JsonValue.h"

namespace mikrobase {

// Strict JSON parser (RFC 8259) for request bodies: nesting limited to 32 levels, invalid UTF-8 escapes refused,
// nothing but white space allowed after the value.
class JsonParser
{
public:
    // false: the text is not valid JSON (the reason is in error)
    static bool Parse(const std::string &text, JsonValue &result, std::string &error);
};

} // namespace mikrobase

#endif // MIKROBASE_JSONPARSER_H
