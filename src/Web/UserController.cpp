#include "UserController.h"

#include <ctime>
#include <map>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

namespace {
int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }
int64_t Clamp(int64_t value, int64_t low, int64_t high) { return value < low ? low : (value > high ? high : value); }
}

void UserController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/users", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        const int64_t ownerId = call->session->ownerId;
        const std::string search = call->Query("search");
        const int64_t limit = Clamp(call->QueryInt("limit", 50), 1, 500);
        const int64_t offset = Clamp(call->QueryInt("offset", 0), 0, 1000000000);
        m_context.users.CountMatching(ownerId, search, [this, call, ownerId, search, limit, offset](RepositoryResult<int64_t> &&count) {
            if (!count.ok) {
                ApiErrors::FromRepository(call, count.error);
                return;
            }
            const int64_t total = count.value;
            m_context.users.Search(ownerId, search, limit, offset, [this, call, total](RepositoryResult<std::vector<User>> &&result) {
                if (!result.ok) {
                    ApiErrors::FromRepository(call, result.error);
                    return;
                }
                auto users = std::make_shared<std::vector<User>>(std::move(result.value));
                std::vector<int64_t> ids;
                for (const User &user : *users)
                    ids.push_back(user.id);
                // the profiles and the number of online sessions of the users on this page
                m_context.userProfiles.ListDetailedByUsers(ids, [this, call, total, users, ids](RepositoryResult<std::vector<UserProfileDetail>> &&profiles) {
                    if (!profiles.ok) {
                        ApiErrors::FromRepository(call, profiles.error);
                        return;
                    }
                    auto details = std::make_shared<std::vector<UserProfileDetail>>(std::move(profiles.value));
                    m_context.sessions.CountActiveByUsers(ids, [call, total, users, details](RepositoryResult<std::map<int64_t, int64_t>> &&online) {
                        if (!online.ok) {
                            ApiErrors::FromRepository(call, online.error);
                            return;
                        }
                        const int64_t now = Now();
                        JsonValue items = JsonValue::MakeArray();
                        for (const User &user : *users) {
                            JsonValue json = ApiJson::FromUser(user);
                            JsonValue list = JsonValue::MakeArray();
                            for (const UserProfileDetail &detail : *details) {
                                if (detail.userProfile.userId == user.id)
                                    list.Push(ApiJson::FromUserProfile(detail, now));
                            }
                            json.Set("profiles", std::move(list));
                            auto count = online.value.find(user.id);
                            json.Set("online", count == online.value.end() ? int64_t(0) : count->second);
                            items.Push(std::move(json));
                        }
                        JsonValue data = JsonValue::MakeObject();
                        data.Set("total", total);
                        data.Set("items", std::move(items));
                        call->Ok(std::move(data));
                    });
                });
            });
        });
    });

    router.Post("/api/users", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { Create(call); });
    router.Get("/api/users/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { Get(call); });
    router.Put("/api/users/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { Update(call); });

    router.Delete("/api/users/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.users.Delete(call->session->ownerId, id, [this, call, id](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            if (result.value == 0) {
                call->Fail(404, "No such user");
                return;
            }
            m_context.KillUser(id, "Admin-Reset");
            m_context.userTokens.RemoveUser(id);
            call->Ok();
        });
    });

    // renewal: every profile of the user is removed and the new one is given
    router.Post("/api/users/:id/renew", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        InputReader in(call->body);
        const int64_t profileId = in.RequiredInt("profileId", 1, INT64_MAX);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        const int64_t ownerId = call->session->ownerId;
        m_context.users.FindById(ownerId, id, [this, call, id, ownerId, profileId](RepositoryResult<std::optional<User>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such user");
                return;
            }
            // the profile must exist for this owner before anything is removed
            m_context.profiles.FindById(ownerId, profileId, [this, call, id, ownerId, profileId](RepositoryResult<std::optional<Profile>> &&profile) {
                if (!profile.ok) {
                    ApiErrors::FromRepository(call, profile.error);
                    return;
                }
                if (!profile.value) {
                    call->Fail(404, "No such profile");
                    return;
                }
                m_context.KillUser(id, "Admin-Reset");     // first: its last bytes must not count into the fresh totals
                m_context.userProfiles.DeleteAllForUser(id, [this, call, id, ownerId, profileId](RepositoryResult<int64_t> &&removed) {
                    if (!removed.ok) {
                        ApiErrors::FromRepository(call, removed.error);
                        return;
                    }
                    m_context.userProfiles.Assign(ownerId, id, profileId, [this, call, id](RepositoryResult<int64_t> &&assigned) {
                        if (!assigned.ok) {
                            ApiErrors::FromRepository(call, assigned.error);
                            return;
                        }
                        m_context.KillUser(id, "Admin-Reset");     // the new profile (speed) applies at the next login
                        m_context.users.ResetTotals(id, [](RepositoryResult<int64_t> &&) {});
                        JsonValue data = JsonValue::MakeObject();
                        data.Set("id", assigned.value);
                        call->Ok(std::move(data));
                    });
                });
            });
        });
    });

    router.Post("/api/users/:id/profiles", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        InputReader in(call->body);
        const int64_t profileId = in.RequiredInt("profileId", 1, INT64_MAX);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        m_context.userProfiles.Assign(call->session->ownerId, id, profileId, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("id", result.value);
            call->Ok(std::move(data), 201);
        });
    });

    router.Delete("/api/users/:id/profiles/:upId", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0, upId = 0;
        if (!call->ParamInt("id", id) || !call->ParamInt("upId", upId)) {
            call->Fail(400, "Bad id");
            return;
        }
        // the user must be the owner's, and the profile the user's
        m_context.users.FindById(call->session->ownerId, id, [this, call, id, upId](RepositoryResult<std::optional<User>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such user");
                return;
            }
            m_context.userProfiles.ListByUser(id, [this, call, id, upId](RepositoryResult<std::vector<UserProfile>> &&list) {
                if (!list.ok) {
                    ApiErrors::FromRepository(call, list.error);
                    return;
                }
                bool belongs = false;
                bool wasActive = false;
                for (const UserProfile &up : list.value) {
                    belongs = belongs || up.id == upId;
                    if (up.id == upId && up.status == UserProfileStatus::Active)
                        wasActive = true;
                }
                if (!belongs) {
                    call->Fail(404, "The user does not have this profile");
                    return;
                }
                m_context.userProfiles.Delete(upId, [this, call, id, upId, wasActive](RepositoryResult<int64_t> &&result) {
                    if (!result.ok) {
                        ApiErrors::FromRepository(call, result.error);
                        return;
                    }
                    // a user that is online must not go on with a profile that no longer exists
                    if (wasActive)
                        m_context.ProfileRemoved(id, upId);
                    call->Ok();
                });
            });
        });
    });

    router.Get("/api/users/:id/sessions", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.sessions.ListByUser(call->session->ownerId, id, Clamp(call->QueryInt("limit", 50), 1, 500),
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

    router.Post("/api/users/:id/disconnect", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.users.FindById(call->session->ownerId, id, [this, call, id](RepositoryResult<std::optional<User>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such user");
                return;
            }
            m_context.KillUser(id, "Admin-Reset");
            call->Ok();
        });
    });
}

void UserController::Create(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    User user;
    user.ownerId = call->session->ownerId;
    user.username = in.RequiredString("username", 1, 64);
    user.password = in.RequiredString("password", 1, 64);
    user.sharedUsers = static_cast<int>(in.OptionalInt("sharedUsers", 1, 1, 1000));
    user.enable = in.OptionalBool("enable", true);
    user.description = in.OptionalString("description", std::string(), 256);
    user.phone = in.OptionalString("phone", std::string(), 32);
    user.email = in.OptionalString("email", std::string(), 128);
    user.telegram = in.OptionalString("telegram", std::string(), 64);
    const int64_t profileId = in.OptionalInt("profileId", 0, 0, INT64_MAX);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }

    m_context.users.Create(user, [this, call, profileId, ownerId = user.ownerId](RepositoryResult<int64_t> &&result) {
        if (!result.ok) {
            ApiErrors::FromRepository(call, result.error, "This username already exists");
            return;
        }
        const int64_t userId = result.value;
        auto finish = [call, userId] {
            JsonValue data = JsonValue::MakeObject();
            data.Set("id", userId);
            call->Ok(std::move(data), 201);
        };
        if (profileId == 0) {
            finish();
            return;
        }
        m_context.userProfiles.Assign(ownerId, userId, profileId, [this, call, ownerId, userId, finish](RepositoryResult<int64_t> &&assigned) {
            if (assigned.ok) {
                finish();
                return;
            }
            // the user must not stay half made: remove it and report why
            m_context.users.Delete(ownerId, userId, [call, error = assigned.error](RepositoryResult<int64_t> &&) {
                ApiErrors::FromRepository(call, error);
            });
        });
    });
}

void UserController::Get(const std::shared_ptr<ApiCall> &call)
{
    int64_t id = 0;
    if (!call->ParamInt("id", id)) {
        call->Fail(400, "Bad id");
        return;
    }
    m_context.users.FindById(call->session->ownerId, id, [this, call, id](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(404, "No such user");
            return;
        }
        auto user = std::make_shared<User>(*found.value);
        m_context.userProfiles.ListDetailedByUser(id, [call, user](RepositoryResult<std::vector<UserProfileDetail>> &&list) {
            if (!list.ok) {
                ApiErrors::FromRepository(call, list.error);
                return;
            }
            JsonValue profiles = JsonValue::MakeArray();
            const int64_t now = Now();
            for (const UserProfileDetail &detail : list.value)
                profiles.Push(ApiJson::FromUserProfile(detail, now));
            JsonValue data = ApiJson::FromUser(*user);
            data.Set("profiles", std::move(profiles));
            call->Ok(std::move(data));
        });
    });
}

void UserController::Update(const std::shared_ptr<ApiCall> &call)
{
    int64_t id = 0;
    if (!call->ParamInt("id", id)) {
        call->Fail(400, "Bad id");
        return;
    }
    m_context.users.FindById(call->session->ownerId, id, [this, call, id](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(404, "No such user");
            return;
        }
        User user = *found.value;
        InputReader in(call->body);
        if (in.Has("username"))
            user.username = in.RequiredString("username", 1, 64);
        if (in.Has("password"))
            user.password = in.RequiredString("password", 1, 64);
        user.sharedUsers = static_cast<int>(in.OptionalInt("sharedUsers", user.sharedUsers, 1, 1000));
        const bool wasEnabled = user.enable;
        user.enable = in.OptionalBool("enable", user.enable);
        user.description = in.OptionalString("description", user.description, 256);
        user.phone = in.OptionalString("phone", user.phone, 32);
        user.email = in.OptionalString("email", user.email, 128);
        user.telegram = in.OptionalString("telegram", user.telegram, 64);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        const bool passwordChanged = in.Has("password") && user.password != found.value->password;
        m_context.users.Update(user, [this, call, id, wasEnabled, enable = user.enable, passwordChanged](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error, "This username already exists");
                return;
            }
            if (wasEnabled && !enable)
                m_context.KillUser(id, "Admin-Reset");
            if ((wasEnabled && !enable) || passwordChanged)
                m_context.userTokens.RemoveUser(id);
            call->Ok();
        });
    });
}

} // namespace mikrobase
