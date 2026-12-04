#include "ApiRouter.h"

#include <map>

#include "Json/JsonParser.h"

namespace mikrobase {

std::vector<std::string> ApiRouter::Split(const std::string &path)
{
    std::vector<std::string> parts;
    size_t position = 0;
    while (position <= path.size()) {
        size_t end = path.find('/', position);
        if (end == std::string::npos)
            end = path.size();
        if (end > position)
            parts.push_back(path.substr(position, end - position));
        position = end + 1;
    }
    return parts;
}

void ApiRouter::Reject(rizweb::HTTPResponse &res, int status, const std::string &message)
{
    JsonValue reply = JsonValue::MakeObject();
    reply.Set("ok", false);
    reply.Set("error", message);
    res.setContentType("application/json; charset=utf-8");
    res.setHeaderField("Cache-Control", "no-store");
    res.write(reply.Dump());
    res.flush(status);
}

void ApiRouter::Add(rizweb::HTTPMethod method, const std::string &pattern, Access access, Handler handler)
{
    m_routes.push_back(Route{method, Split(pattern), access, std::move(handler)});
}

bool ApiRouter::Dispatch(const Site &site, const std::string &path, rizweb::HTTPClient &client, rizweb::HTTPRequest &req,
                         rizweb::HTTPResponse &res)
{
    const std::vector<std::string> parts = Split(path);
    const Route *found = nullptr;
    std::map<std::string, std::string> params;
    for (const Route &route : m_routes) {
        if (route.method != req.method() || route.segments.size() != parts.size())
            continue;
        std::map<std::string, std::string> candidate;
        bool same = true;
        for (size_t i = 0; i < parts.size() && same; ++i) {
            if (!route.segments[i].empty() && route.segments[i][0] == ':')
                candidate[route.segments[i].substr(1)] = parts[i];
            else
                same = route.segments[i] == parts[i];
        }
        if (same) {
            found = &route;
            params = std::move(candidate);
            break;
        }
    }
    if (!found)
        return false;

    if (m_maintenance && m_maintenance->load() && req.method() != rizweb::HTTPMethod::Get && found->access != Access::Public) {
        Reject(res, 503, "MikroBase is switching its database, try again in a minute");
        return true;
    }

    const std::string token = rizweb::HTTPCookie::value(req.headerField("Cookie"), m_cookieName);
    std::optional<WebSession> session;
    if (!token.empty())
        session = m_tokens.Find(token);
    // a sign-in made on the address of another owner is not valid here
    if (session && site.ownerId != 0 && session->ownerId != site.ownerId)
        session.reset();

    if (found->access != Access::Public) {
        if (!session) {
            Reject(res, 401, "Sign in first");
            return true;
        }
        const bool ownerSession = session->kind == WebSession::Kind::Owner;
        if (found->access == Access::User ? ownerSession : !ownerSession) {
            Reject(res, 403, "Not allowed here");
            return true;
        }
        if (found->access == Access::MainOwner && !session->isMain) {
            Reject(res, 403, "Only the main owner can do this");
            return true;
        }
    }

    JsonValue body;
    if (!req.body().empty()) {
        const std::string *type = req.headerField("Content-Type");
        if (!type || type->compare(0, 16, "application/json") != 0) {
            Reject(res, 415, "Content-Type must be application/json");
            return true;
        }
        std::string error;
        if (!JsonParser::Parse(req.body(), body, error)) {
            Reject(res, 400, "Invalid JSON: " + error);
            return true;
        }
    }

    auto call = std::make_shared<ApiCall>(res.defer(), m_cookieName, site.prefix.empty() ? std::string("/") : site.prefix + "/", m_secureCookie);
    call->clientIp = client.clientIp();
    call->siteOwnerId = site.ownerId;
    call->token = token;
    call->session = session;
    call->body = std::move(body);
    call->params = std::move(params);
    const rizweb::HTTPHeaderfields &query = req.queryFields();
    for (size_t i = 0; query.fieldByIndex(i) && query.fieldNameByIndex(i); ++i)
        call->query[*query.fieldNameByIndex(i)] = *query.fieldByIndex(i);

    try {
        found->handler(call);
    } catch (const std::exception &) {
        call->Fail(500, "Internal error");
    }
    return true;
}

} // namespace mikrobase
