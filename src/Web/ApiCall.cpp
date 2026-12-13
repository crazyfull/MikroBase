#include "ApiCall.h"

#include <cstdlib>

namespace mikrobase {

ApiCall::ApiCall(std::shared_ptr<rizweb::AsyncResponse> async, std::string cookieName, std::string cookiePath, bool secureCookie)
    : m_async(std::move(async)), m_cookieName(std::move(cookieName)), m_cookiePath(std::move(cookiePath)), m_secureCookie(secureCookie)
{
}

std::string ApiCall::Param(const std::string &name) const
{
    auto it = params.find(name);
    return it == params.end() ? std::string() : it->second;
}

std::string ApiCall::Query(const std::string &name) const
{
    auto it = query.find(name);
    return it == query.end() ? std::string() : it->second;
}

static bool ParseWholeNumber(const std::string &text, int64_t &value)
{
    if (text.empty() || text.size() > 18)
        return false;
    size_t start = text[0] == '-' ? 1 : 0;
    if (start == text.size())
        return false;
    for (size_t i = start; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9')
            return false;
    }
    value = std::strtoll(text.c_str(), nullptr, 10);
    return true;
}

int64_t ApiCall::QueryInt(const std::string &name, int64_t fallback) const
{
    int64_t value = 0;
    return ParseWholeNumber(Query(name), value) ? value : fallback;
}

bool ApiCall::ParamInt(const std::string &name, int64_t &value) const
{
    return ParseWholeNumber(Param(name), value);
}

void ApiCall::Ok(JsonValue data, int status)
{
    JsonValue reply = JsonValue::MakeObject();
    reply.Set("ok", true);
    reply.Set("data", std::move(data));
    Send(status, reply.Dump());
}

void ApiCall::Fail(int status, const std::string &message)
{
    JsonValue reply = JsonValue::MakeObject();
    reply.Set("ok", false);
    reply.Set("error", message);
    Send(status, reply.Dump());
}

void ApiCall::Fail(int status, const std::string &message, const std::string &code)
{
    JsonValue reply = JsonValue::MakeObject();
    reply.Set("ok", false);
    reply.Set("error", message);
    reply.Set("code", code);
    Send(status, reply.Dump());
}

void ApiCall::SetSessionCookie(const std::string &value, int maxAgeSeconds)
{
    m_setCookie = true;
    m_cookieValue = value;
    m_cookieMaxAge = maxAgeSeconds;
}

void ApiCall::Send(int status, const std::string &json)
{
    if (m_answered.exchange(true))
        return;

    const bool setCookie = m_setCookie;
    const std::string cookieName = m_cookieName;
    const std::string cookiePath = m_cookiePath;
    const std::string cookieValue = m_cookieValue;
    const int maxAge = m_cookieMaxAge;
    const bool secure = m_secureCookie;

    m_async->respond([=](rizweb::HTTPResponse &out) {
        out.setContentType("application/json; charset=utf-8");
        out.setHeaderField("Cache-Control", "no-store");
        if (setCookie) {
            rizweb::CookieOptions options;
            options.httpOnly = true;
            options.sameSite = "Strict";
            options.secure = secure;
            options.path = cookiePath;
            options.maxAgeSeconds = cookieValue.empty() ? 0 : maxAge;
            // an empty value with maxAge 0 would make a session cookie: expire it with a one second life instead
            if (cookieValue.empty())
                options.maxAgeSeconds = 1;
            out.setCookie(cookieName, cookieValue, options);
        }
        out.write(json);
        out.flush(status);
    });
}

} // namespace mikrobase
