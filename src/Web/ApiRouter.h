#ifndef MIKROBASE_APIROUTER_H
#define MIKROBASE_APIROUTER_H

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ApiCall.h"
#include "TokenStore.h"
#include "clsWEBMaster.h"

namespace mikrobase {

// The API routes of one panel (owner panel or user portal) and what every route needs before the controller runs:
// finds the session from the cookie, checks the access level, requires "Content-Type: application/json" for
// requests with a body (a plain HTML form of another site cannot send that), parses the body and defers the answer.
// WebApp finds the right router for a request (SiteTable) and calls Dispatch().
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

    // The address the request came to.
    struct Site
    {
        int64_t ownerId = 0;     // 0 = default site; otherwise only this owner (or its users) belongs here
        std::string prefix;      // "" or "/path"
    };

    ApiRouter(TokenStore &tokens, std::string cookieName, bool secureCookie)
        : m_tokens(tokens), m_cookieName(std::move(cookieName)), m_secureCookie(secureCookie)
    {
    }

    void Get(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Get, pattern, access, std::move(handler)); }
    void Post(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Post, pattern, access, std::move(handler)); }
    void Put(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Put, pattern, access, std::move(handler)); }
    void Delete(const std::string &pattern, Access access, Handler handler) { Add(rizweb::HTTPMethod::Delete, pattern, access, std::move(handler)); }

    // While *flag is true, requests that change data are answered with 503.
    void SetMaintenanceFlag(const std::atomic<bool> *flag) { m_maintenance = flag; }

    // path: the URL path without the site prefix ("/api/users/5"). False: no route (the caller answers 404).
    bool Dispatch(const Site &site, const std::string &path, rizweb::HTTPClient &client, rizweb::HTTPRequest &req,
                  rizweb::HTTPResponse &res);

private:
    struct Route
    {
        rizweb::HTTPMethod method;
        std::vector<std::string> segments;      // ":name" = parameter
        Access access;
        Handler handler;
    };

    void Add(rizweb::HTTPMethod method, const std::string &pattern, Access access, Handler handler);
    static std::vector<std::string> Split(const std::string &path);
    static void Reject(rizweb::HTTPResponse &res, int status, const std::string &message);

    TokenStore &m_tokens;
    std::string m_cookieName;
    bool m_secureCookie;
    const std::atomic<bool> *m_maintenance = nullptr;
    std::vector<Route> m_routes;
};

} // namespace mikrobase

#endif // MIKROBASE_APIROUTER_H
