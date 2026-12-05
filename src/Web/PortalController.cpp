#include "PortalController.h"

#include <ctime>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

namespace {
int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }

bool SamePassword(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
}

void PortalController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Post("/api/login", Access::Public, [this](const std::shared_ptr<ApiCall> &c) { Login(c); });
    router.Post("/api/logout", Access::Public, [this](const std::shared_ptr<ApiCall> &call) {
        if (!call->token.empty())
            m_context.userTokens.Remove(call->token);
        call->SetSessionCookie(std::string(), 0);
        call->Ok();
    });
    router.Get("/api/me", Access::User, [this](const std::shared_ptr<ApiCall> &c) { Me(c); });
    router.Post("/api/password", Access::User, [this](const std::shared_ptr<ApiCall> &c) { ChangePassword(c); });
    router.Get("/api/sessions", Access::User, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t limit = call->QueryInt("limit", 50);
        limit = limit < 1 ? 1 : (limit > 200 ? 200 : limit);
        m_context.sessions.ListByUser(call->session->ownerId, call->session->userId, limit,
                                      [call](RepositoryResult<std::vector<SessionRecord>> &&result) {
                                          if (!result.ok) {
                                              ApiErrors::FromRepository(call, result.error);
                                              return;
                                          }
                                          JsonValue items = JsonValue::MakeArray();
                                          for (const SessionRecord &session : result.value)
                                              items.Push(ApiJson::FromSession(session));
                                          call->Ok(std::move(items));
                                      });
    });
}

void PortalController::Login(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 64);
    const std::string seller = in.OptionalString("seller", std::string(), 64);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }
    const std::string key = LoginThrottle::MakeKey(call->clientIp, username);
    if (m_context.userLogins.IsBlocked(key)) {
        call->Fail(429, "Too many failed attempts, try again in a few minutes");
        return;
    }

    if (call->siteOwnerId != 0) {
        // the portal address of one owner: only its own users can sign in here
        m_context.users.FindByUsername(call->siteOwnerId, username, [this, call, key, password](RepositoryResult<std::optional<User>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value || !SamePassword(found.value->password, password)) {
                m_context.userLogins.Failure(key);
                call->Fail(401, "Wrong username or password");
                return;
            }
            StartSession(call, *found.value, key);
        });
        return;
    }

    m_context.users.FindAllByUsername(username, [this, call, key, password, seller](RepositoryResult<std::vector<User>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        auto matches = std::make_shared<std::vector<User>>();
        for (const User &user : found.value) {
            if (SamePassword(user.password, password))
                matches->push_back(user);
        }
        if (matches->empty()) {
            m_context.userLogins.Failure(key);
            call->Fail(401, "Wrong username or password");
            return;
        }
        if (matches->size() == 1) {
            StartSession(call, matches->front(), key);
            return;
        }
        if (seller.empty()) {
            call->Fail(409, "Several sellers have this username: enter the name of your seller");
            return;
        }
        m_context.owners.FindByUsername(seller, [this, call, key, matches](RepositoryResult<std::optional<Owner>> &&owner) {
            if (owner.ok && owner.value) {
                for (const User &user : *matches) {
                    if (user.ownerId == owner.value->id) {
                        StartSession(call, user, key);
                        return;
                    }
                }
            }
            m_context.userLogins.Failure(key);
            call->Fail(401, "Wrong username or password");
        });
    });
}

void PortalController::StartSession(const std::shared_ptr<ApiCall> &call, const User &user, const std::string &key)
{
    // the users of a disabled owner cannot sign in
    m_context.owners.FindById(user.ownerId, [this, call, user, key](RepositoryResult<std::optional<Owner>> &&owner) {
        if (!owner.ok) {
            ApiErrors::FromRepository(call, owner.error);
            return;
        }
        if (!owner.value || !owner.value->enable) {
            m_context.userLogins.Failure(key);
            call->Fail(401, "Wrong username or password");
            return;
        }
        FinishLogin(call, user, key);
    });
}

void PortalController::FinishLogin(const std::shared_ptr<ApiCall> &call, const User &user, const std::string &key)
{
    m_context.userLogins.Success(key);
    WebSession session;
    session.kind = WebSession::Kind::User;
    session.ownerId = user.ownerId;
    session.userId = user.id;
    session.username = user.username;
    const std::string token = m_context.userTokens.Create(session);
    if (token.empty()) {
        call->Fail(500, "Cannot create a session");
        return;
    }
    call->SetSessionCookie(token, static_cast<int>(m_context.userTokens.TtlSeconds()));
    JsonValue data = JsonValue::MakeObject();
    data.Set("username", user.username);
    call->Ok(std::move(data));
}

void PortalController::Me(const std::shared_ptr<ApiCall> &call)
{
    const int64_t ownerId = call->session->ownerId;
    const int64_t userId = call->session->userId;
    m_context.users.FindById(ownerId, userId, [this, call, ownerId, userId](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(401, "Sign in first");
            return;
        }
        auto user = std::make_shared<User>(*found.value);
        m_context.userProfiles.ListDetailedByUser(userId, [this, call, ownerId, userId, user](RepositoryResult<std::vector<UserProfileDetail>> &&list) {
            if (!list.ok) {
                ApiErrors::FromRepository(call, list.error);
                return;
            }
            auto profiles = std::make_shared<std::vector<UserProfileDetail>>(std::move(list.value));
            m_context.sessions.ListByUser(ownerId, userId, 20, [this, call, ownerId, user, profiles](RepositoryResult<std::vector<SessionRecord>> &&sessions) {
                if (!sessions.ok) {
                    ApiErrors::FromRepository(call, sessions.error);
                    return;
                }
                auto recent = std::make_shared<std::vector<SessionRecord>>(std::move(sessions.value));
                m_context.owners.FindById(ownerId, [call, user, profiles, recent](RepositoryResult<std::optional<Owner>> &&owner) {
                    const int64_t now = Now();
                    JsonValue data = JsonValue::MakeObject();
                    data.Set("username", user->username);
                    data.Set("enable", user->enable);
                    data.Set("sharedUsers", user->sharedUsers);
                    data.Set("createdAt", user->createdAt);
                    data.Set("totalDownload", user->totalDownload);
                    data.Set("totalUpload", user->totalUpload);
                    data.Set("totalUptime", user->totalUptime);
                    data.Set("seller", owner.ok && owner.value ? owner.value->name : std::string());

                    JsonValue profileList = JsonValue::MakeArray();
                    for (const UserProfileDetail &detail : *profiles)
                        profileList.Push(ApiJson::FromUserProfile(detail, now));
                    data.Set("profiles", std::move(profileList));

                    int64_t online = 0, download = 0, upload = 0;
                    JsonValue sessionList = JsonValue::MakeArray();
                    for (const SessionRecord &session : *recent) {
                        online += session.active ? 1 : 0;
                        download += session.downloadBytes;
                        upload += session.uploadBytes;
                        sessionList.Push(ApiJson::FromSession(session));
                    }
                    data.Set("onlineSessions", online);
                    data.Set("recentDownloadBytes", download);
                    data.Set("recentUploadBytes", upload);
                    data.Set("sessions", std::move(sessionList));
                    call->Ok(std::move(data));
                });
            });
        });
    });
}

void PortalController::ChangePassword(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string current = in.RequiredString("currentPassword", 1, 64);
    const std::string fresh = in.RequiredString("newPassword", 4, 64);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }
    const int64_t ownerId = call->session->ownerId;
    const int64_t userId = call->session->userId;
    m_context.users.FindById(ownerId, userId, [this, call, ownerId, userId, current, fresh](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(401, "Sign in first");
            return;
        }
        if (!SamePassword(found.value->password, current)) {
            call->Fail(403, "The current password is wrong");
            return;
        }
        m_context.users.ChangePassword(ownerId, userId, fresh, [this, call, userId](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            m_context.userTokens.RemoveUser(userId, call->token);
            call->Ok();
        });
    });
}

} // namespace mikrobase
