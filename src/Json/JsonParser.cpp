#include "JsonParser.h"

#include <cerrno>
#include <cstdlib>

namespace mikrobase {

namespace {

constexpr int MaxDepth = 32;

class Reader
{
public:
    explicit Reader(const std::string &text) : m_text(text) {}

    bool ParseDocument(JsonValue &result, std::string &error)
    {
        SkipSpace();
        if (!ParseValue(result, 0)) {
            error = m_error + " at position " + std::to_string(m_position);
            return false;
        }
        SkipSpace();
        if (m_position != m_text.size()) {
            error = "unexpected data after the value at position " + std::to_string(m_position);
            return false;
        }
        return true;
    }

private:
    bool Fail(const char *message)
    {
        m_error = message;
        return false;
    }

    void SkipSpace()
    {
        while (m_position < m_text.size()) {
            const char c = m_text[m_position];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
                ++m_position;
            else
                break;
        }
    }

    bool Literal(const char *word)
    {
        size_t length = 0;
        while (word[length])
            ++length;
        if (m_text.compare(m_position, length, word) != 0)
            return false;
        m_position += length;
        return true;
    }

    bool ParseValue(JsonValue &value, int depth)
    {
        if (depth > MaxDepth)
            return Fail("nested too deep");
        if (m_position >= m_text.size())
            return Fail("unexpected end");
        const char c = m_text[m_position];
        if (c == '{')
            return ParseObject(value, depth);
        if (c == '[')
            return ParseArray(value, depth);
        if (c == '"') {
            std::string text;
            if (!ParseString(text))
                return false;
            value = JsonValue(std::move(text));
            return true;
        }
        if (c == 't') {
            if (!Literal("true"))
                return Fail("bad literal");
            value = JsonValue(true);
            return true;
        }
        if (c == 'f') {
            if (!Literal("false"))
                return Fail("bad literal");
            value = JsonValue(false);
            return true;
        }
        if (c == 'n') {
            if (!Literal("null"))
                return Fail("bad literal");
            value = JsonValue();
            return true;
        }
        return ParseNumber(value);
    }

    bool ParseNumber(JsonValue &value)
    {
        const size_t start = m_position;
        if (m_position < m_text.size() && m_text[m_position] == '-')
            ++m_position;
        if (m_position >= m_text.size() || !IsDigit(m_text[m_position]))
            return Fail("bad number");
        if (m_text[m_position] == '0') {
            ++m_position;
        } else {
            while (m_position < m_text.size() && IsDigit(m_text[m_position]))
                ++m_position;
        }
        bool isInteger = true;
        if (m_position < m_text.size() && m_text[m_position] == '.') {
            isInteger = false;
            ++m_position;
            if (m_position >= m_text.size() || !IsDigit(m_text[m_position]))
                return Fail("bad number");
            while (m_position < m_text.size() && IsDigit(m_text[m_position]))
                ++m_position;
        }
        if (m_position < m_text.size() && (m_text[m_position] == 'e' || m_text[m_position] == 'E')) {
            isInteger = false;
            ++m_position;
            if (m_position < m_text.size() && (m_text[m_position] == '+' || m_text[m_position] == '-'))
                ++m_position;
            if (m_position >= m_text.size() || !IsDigit(m_text[m_position]))
                return Fail("bad number");
            while (m_position < m_text.size() && IsDigit(m_text[m_position]))
                ++m_position;
        }
        const std::string token = m_text.substr(start, m_position - start);
        if (isInteger) {
            errno = 0;
            const long long number = std::strtoll(token.c_str(), nullptr, 10);
            if (errno == 0) {
                value = JsonValue(static_cast<int64_t>(number));
                return true;
            }
        }
        value = JsonValue(std::strtod(token.c_str(), nullptr));
        return true;
    }

    static bool IsDigit(char c) { return c >= '0' && c <= '9'; }

    static int HexValue(char c)
    {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    }

    bool ParseHex4(unsigned &code)
    {
        if (m_position + 4 > m_text.size())
            return false;
        code = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit = HexValue(m_text[m_position + i]);
            if (digit < 0)
                return false;
            code = code * 16 + static_cast<unsigned>(digit);
        }
        m_position += 4;
        return true;
    }

    static void AppendUtf8(std::string &out, unsigned code)
    {
        if (code < 0x80) {
            out.push_back(static_cast<char>(code));
        } else if (code < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else if (code < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (code >> 18)));
            out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }
    }

    bool ParseString(std::string &out)
    {
        ++m_position;   // the opening quote
        while (m_position < m_text.size()) {
            const unsigned char c = static_cast<unsigned char>(m_text[m_position++]);
            if (c == '"')
                return true;
            if (c < 0x20)
                return Fail("control character in a string");
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (m_position >= m_text.size())
                return Fail("unexpected end");
            const char escape = m_text[m_position++];
            switch (escape) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned code = 0;
                if (!ParseHex4(code))
                    return Fail("bad \\u escape");
                if (code >= 0xD800 && code <= 0xDBFF) {
                    unsigned low = 0;
                    if (m_position + 2 > m_text.size() || m_text[m_position] != '\\' || m_text[m_position + 1] != 'u')
                        return Fail("lone surrogate");
                    m_position += 2;
                    if (!ParseHex4(low) || low < 0xDC00 || low > 0xDFFF)
                        return Fail("bad surrogate pair");
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                } else if (code >= 0xDC00 && code <= 0xDFFF) {
                    return Fail("lone surrogate");
                }
                AppendUtf8(out, code);
                break;
            }
            default:
                return Fail("bad escape");
            }
        }
        return Fail("unterminated string");
    }

    bool ParseArray(JsonValue &value, int depth)
    {
        ++m_position;
        value = JsonValue::MakeArray();
        SkipSpace();
        if (m_position < m_text.size() && m_text[m_position] == ']') {
            ++m_position;
            return true;
        }
        while (true) {
            SkipSpace();
            JsonValue item;
            if (!ParseValue(item, depth + 1))
                return false;
            value.Push(std::move(item));
            SkipSpace();
            if (m_position >= m_text.size())
                return Fail("unexpected end");
            const char c = m_text[m_position++];
            if (c == ']')
                return true;
            if (c != ',')
                return Fail("expected , or ]");
        }
    }

    bool ParseObject(JsonValue &value, int depth)
    {
        ++m_position;
        value = JsonValue::MakeObject();
        SkipSpace();
        if (m_position < m_text.size() && m_text[m_position] == '}') {
            ++m_position;
            return true;
        }
        while (true) {
            SkipSpace();
            if (m_position >= m_text.size() || m_text[m_position] != '"')
                return Fail("expected a key");
            std::string key;
            if (!ParseString(key))
                return false;
            SkipSpace();
            if (m_position >= m_text.size() || m_text[m_position++] != ':')
                return Fail("expected :");
            SkipSpace();
            JsonValue item;
            if (!ParseValue(item, depth + 1))
                return false;
            value.Set(key, std::move(item));
            SkipSpace();
            if (m_position >= m_text.size())
                return Fail("unexpected end");
            const char c = m_text[m_position++];
            if (c == '}')
                return true;
            if (c != ',')
                return Fail("expected , or }");
        }
    }

    const std::string &m_text;
    size_t m_position = 0;
    std::string m_error;
};

} // namespace

bool JsonParser::Parse(const std::string &text, JsonValue &result, std::string &error)
{
    Reader reader(text);
    JsonValue parsed;
    if (!reader.ParseDocument(parsed, error))
        return false;
    result = std::move(parsed);
    return true;
}

} // namespace mikrobase
