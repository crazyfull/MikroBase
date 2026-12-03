#ifndef MIKROBASE_APIROUTER_H
#define MIKROBASE_APIROUTER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ApiCall.h"
#include "TokenStore.h"
#include "clsWEBMaster.h"

namespace mikrobase {

// Puts API routes on a RizWEB server and does what every route needs before the controller runs:
// finds the session from the cookie, checks the access level, requires "Content-Type: application/json" for
// requests with a body (a plain HTML form of another site cannot send that), parses the body and defers the answer.
class ApiRouter
{
public:
    enum class Access
    {
        Public,         // no sign-in needed (login)
        Owner,          // a signed-in owner
        MainOwner,      // the main owner only
        User            // a signed-in end user
    };

    typedef std::function<void(const std::shared_ptr<ApiCall> &)> Handler;

    ApiRouter(rizweb::WEBMaster &web, TokenStore &tokens, std::string cookieName, bool secureCookie)
        : m_web(web), m_tokens(tokens), m_cookieName(std::move(cookieName)), m_secureCookie(secureCookie)
    {
    }

    void Get(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Get, pattern, access, std::move(handler)); }
    void Post(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Post, pattern, access, std::move(handler)); }
    void Put(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Put, pattern, access, std::move(handler)); }
    void Delete(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Delete, pattern, access, std::move(handler)); }

    const std::string &CookieName() const { return m_cookieName; }

private:
    void Add(rizweb::HTTPMethod method, const std::string &pattern, Access access, Handler handler);
    static std::vector<std::string> ParamNames(const std::string &pattern);
    static void Reject(rizweb::HTTPResponse &res, int status, const std::string &message);

    rizweb::WEBMaster &m_web;
    TokenStore &m_tokens;
    std::string m_cookieName;
    bool m_secureCookie;
};

} // namespace mikrobase

#endif // MIKROBASE_APIROUTER_H
