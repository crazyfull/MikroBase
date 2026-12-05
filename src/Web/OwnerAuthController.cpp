#include "OwnerAuthController.h"

#include "ApiErrors.h"
#include "ApiJson.h"
#include "Core/BuildInfo.h"
#include "InputReader.h"

namespace mikrobase {

void OwnerAuthController::Register(ApiRouter &router)
{
    router.Post("/api/login", ApiRouter::Access::Public, [this](const std::shared_ptr<ApiCall> &c) { Login(c); });
    router.Post("/api/logout", ApiRouter::Access::Public, [this](const std::shared_ptr<ApiCall> &c) { Logout(c); });
    router.Get("/api/me", ApiRouter::Access::Owner, [this](const std::shared_ptr<ApiCall> &c) { Me(c); });
    router.Post("/api/me/password", ApiRouter::Access::Owner, [this](const std::shared_ptr<ApiCall> &c) { ChangePassword(c); });
}

void OwnerAuthController::Login(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 256);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }

    const std::string key = LoginThrottle::MakeKey(call->clientIp, username);
    if (m_context.ownerLogins.IsBlocked(key)) {
        call->Fail(429, "Too many failed attempts, try again in a few minutes");
        return;
    }

    m_context.owners.Authenticate(username, password, [this, call, key](RepositoryResult<std::optional<Owner>> &&result) {
        if (!result.ok) {
            ApiErrors::FromRepository(call, result.error);
            return;
        }
        if (!result.value) {
            m_context.ownerLogins.Failure(key);
            call->Fail(401, "Wrong username or password");
            return;
        }
        if (call->siteOwnerId != 0 && result.value->id != call->siteOwnerId) {
            // this address belongs to another owner
            m_context.ownerLogins.Failure(key);
            call->Fail(401, "Wrong username or password");
            return;
        }
        m_context.ownerLogins.Success(key);

        WebSession session;
        session.kind = WebSession::Kind::Owner;
        session.ownerId = result.value->id;
        session.isMain = result.value->isMain;
        session.username = result.value->username;
        const std::string token = m_context.ownerTokens.Create(session);
        if (token.empty()) {
            call->Fail(500, "Cannot create a session");
            return;
        }
        call->SetSessionCookie(token, kCookieSeconds);
        JsonValue data = JsonValue::MakeObject();
        JsonValue owner = ApiJson::FromOwner(*result.value);
        owner.Set("version", BuildInfo::AppVersion());
        data.Set("owner", std::move(owner));
        call->Ok(std::move(data));
    });
}

void OwnerAuthController::Logout(const std::shared_ptr<ApiCall> &call)
{
    if (!call->token.empty())
        m_context.ownerTokens.Remove(call->token);
    call->SetSessionCookie(std::string(), 0);
    call->Ok();
}

void OwnerAuthController::Me(const std::shared_ptr<ApiCall> &call)
{
    m_context.owners.FindById(call->session->ownerId, [call](RepositoryResult<std::optional<Owner>> &&result) {
        if (!result.ok) {
            ApiErrors::FromRepository(call, result.error);
            return;
        }
        if (!result.value) {
            call->Fail(401, "Sign in first");
            return;
        }
        JsonValue data = JsonValue::MakeObject();
        JsonValue owner = ApiJson::FromOwner(*result.value);
        owner.Set("version", BuildInfo::AppVersion());
        data.Set("owner", std::move(owner));
        call->Ok(std::move(data));
    });
}

void OwnerAuthController::ChangePassword(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string current = in.RequiredString("currentPassword", 1, 256);
    const std::string fresh = in.RequiredString("newPassword", 6, 256);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }

    const std::string username = call->session->username;
    const int64_t ownerId = call->session->ownerId;
    m_context.owners.Authenticate(username, current, [this, call, ownerId, fresh](RepositoryResult<std::optional<Owner>> &&result) {
        if (!result.ok) {
            ApiErrors::FromRepository(call, result.error);
            return;
        }
        if (!result.value) {
            call->Fail(403, "The current password is wrong");
            return;
        }
        m_context.owners.ChangePassword(ownerId, fresh, [this, call, ownerId](RepositoryResult<int64_t> &&changed) {
            if (!changed.ok) {
                ApiErrors::FromRepository(call, changed.error);
                return;
            }
            m_context.ownerTokens.RemoveOwner(ownerId, call->token);     // every other sign-in ends
            call->Ok();
        });
    });
}

} // namespace mikrobase
