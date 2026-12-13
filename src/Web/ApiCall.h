#ifndef MIKROBASE_APICALL_H
#define MIKROBASE_APICALL_H

#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "Json/JsonValue.h"
#include "WebSession.h"
#include "clsWEBMaster.h"

namespace mikrobase {

// One API request as the controllers see it: the parsed JSON body, the URL parameters, the session of the caller,
// and the way to answer. The answer may be given later from any thread (a database callback); only the first
// answer counts. The reply is always {"ok":true,"data":...} or {"ok":false,"error":"..."}.
// the cookie of a sign-in lives long; the server side token store ends idle sign-ins (setting web.session_minutes)
constexpr int kCookieSeconds = 400 * 24 * 3600;

class ApiCall
{
public:
    ApiCall(std::shared_ptr<rizweb::AsyncResponse> async, std::string cookieName, std::string cookiePath, bool secureCookie);

    // ---- the request
    std::string clientIp;
    int64_t siteOwnerId = 0;                    // the owner this address belongs to (0 = the default panel)
    std::string token;                          // cookie value of the caller ("" = none)
    std::optional<WebSession> session;
    JsonValue body;                             // null when the request had no body
    std::map<std::string, std::string> params;  // ":id" parts of the path
    std::map<std::string, std::string> query;   // ?a=b

    std::string Param(const std::string &name) const;
    std::string Query(const std::string &name) const;
    int64_t QueryInt(const std::string &name, int64_t fallback) const;
    // The ":name" path parameter as a number; false when it is missing or not a whole number.
    bool ParamInt(const std::string &name, int64_t &value) const;

    // ---- the answer
    void Ok(JsonValue data = JsonValue(), int status = 200);
    void Fail(int status, const std::string &message);
    // The same with a fixed word for programs (the VPN app): {"ok":false,"error":"...","code":"invalid_credentials"}
    void Fail(int status, const std::string &message, const std::string &code);

    // The session cookie the answer sets (maxAgeSeconds 0 with an empty value removes it).
    void SetSessionCookie(const std::string &value, int maxAgeSeconds);

    bool Answered() const { return m_answered.load(); }

private:
    void Send(int status, const std::string &json);

    std::shared_ptr<rizweb::AsyncResponse> m_async;
    std::string m_cookieName;
    std::string m_cookiePath;
    bool m_secureCookie;
    std::atomic<bool> m_answered{false};
    bool m_setCookie = false;
    std::string m_cookieValue;
    int m_cookieMaxAge = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_APICALL_H
