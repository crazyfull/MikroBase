#include "ApiRouter.h"

#include "Json/JsonParser.h"

namespace mikrobase {

std::vector<std::string> ApiRouter::ParamNames(const std::string &pattern)
{
    std::vector<std::string> names;
    size_t position = 0;
    while ((position = pattern.find(':', position)) != std::string::npos) {
        size_t end = pattern.find('/', position);
        if (end == std::string::npos)
            end = pattern.size();
        names.push_back(pattern.substr(position + 1, end - position - 1));
        position = end;
    }
    return names;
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
    TokenStore *tokens = &m_tokens;
    const std::string cookieName = m_cookieName;
    const bool secure = m_secureCookie;

    rizweb::RouteHandler route = [=](rizweb::HTTPClient &client, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res) {
        const std::string token = rizweb::HTTPCookie::value(req.headerField("Cookie"), cookieName);
        std::optional<WebSession> session;
        if (!token.empty())
            session = tokens->Find(token);

        if (access != Access::Public) {
            if (!session) {
                Reject(res, 401, "Sign in first");
                return;
            }
            const bool ownerSession = session->kind == WebSession::Kind::Owner;
            if (access == Access::User ? ownerSession : !ownerSession) {
                Reject(res, 403, "Not allowed here");
                return;
            }
            if (access == Access::MainOwner && !session->isMain) {
                Reject(res, 403, "Only the main owner can do this");
                return;
            }
        }

        JsonValue body;
        if (!req.body().empty()) {
            const std::string *type = req.headerField("Content-Type");
            if (!type || type->compare(0, 16, "application/json") != 0) {
                Reject(res, 415, "Content-Type must be application/json");
                return;
            }
            std::string error;
            if (!JsonParser::Parse(req.body(), body, error)) {
                Reject(res, 400, "Invalid JSON: " + error);
                return;
            }
        }

        auto call = std::make_shared<ApiCall>(res.defer(), cookieName, secure);
        call->clientIp = client.clientIp();
        call->token = token;
        call->session = session;
        call->body = std::move(body);
        const rizweb::HTTPHeaderfields &query = req.queryFields();
        for (size_t i = 0; query.fieldByIndex(i) && query.fieldNameByIndex(i); ++i)
            call->query[*query.fieldNameByIndex(i)] = *query.fieldByIndex(i);
        for (const std::string &name : ParamNames(pattern))
            call->params[name] = req.param(name);

        try {
            handler(call);
        } catch (const std::exception &) {
            call->Fail(500, "Internal error");
        }
    };

    switch (method) {
    case rizweb::HTTPMethod::Get: m_web.get(pattern, route); break;
    case rizweb::HTTPMethod::Post: m_web.post(pattern, route); break;
    case rizweb::HTTPMethod::Put: m_web.put(pattern, route); break;
    case rizweb::HTTPMethod::Delete: m_web.del(pattern, route); break;
    default: break;
    }
}

} // namespace mikrobase
