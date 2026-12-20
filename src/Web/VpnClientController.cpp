#include "VpnClientController.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <ctime>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"
#include "Repositories/MetricsRepository.h"
#include "VpnJson.h"

namespace mikrobase {

void VpnClientController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;
    router.Post("/api/client/v1/sync", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { Sync(call); });
    router.Post("/api/client/v1/notices/seen", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { Seen(call); });
    router.Post("/api/client/v1/sessions", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { Sessions(call); });
    router.Post("/api/client/v1/password", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { ChangePassword(call); });
}

// Only the requests of a user that signed in are counted (and the texts are cleaned and bounded): the history of the
// clients cannot be filled by anybody who knows the address.
void VpnClientController::CountRequest(const std::shared_ptr<ApiCall> &call, const User &user)
{
    if (m_context.metrics)
        m_context.metrics->RecordClient(user.ownerId, ClientStats::InfoFrom(call->body));
}

void VpnClientController::Sync(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 64);
    const std::string seller = in.OptionalString("seller", std::string(), 64);
    const std::string etag = in.OptionalString("etag", std::string(), 64);
    if (!in.Ok()) {
        call->Fail(400, in.Error(), "bad_request");
        return;
    }
    m_authenticator.Authenticate(call, username, password, seller, [this, call, etag](UserAuthenticator::Outcome outcome, const User &user, const std::string &error) {
        if (UserAuthenticator::AnswerFailure(call, outcome, error, true))
            return;
        CountRequest(call, user);
        if (!user.enable) {
            // a switched off user cannot use the VPN either; the app keeps what it has and shows the message
            call->Fail(403, "This account is disabled", "account_disabled");
            return;
        }
        const int64_t ownerId = user.ownerId;
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        m_vpn.GetSettings(ownerId, [this, call, etag, user, ownerId, now](RepositoryResult<VpnSettings> &&settings) {
            if (!settings.ok) {
                ApiErrors::FromRepository(call, settings.error);
                return;
            }
            auto content = std::make_shared<JsonValue>(JsonValue::MakeObject());
            content->Set("settings", VpnJson::SettingsClient(settings.value));
            m_vpn.ListConfigs(ownerId, true, [this, call, etag, user, ownerId, now, content](RepositoryResult<std::vector<VpnConfig>> &&configs) {
                if (!configs.ok) {
                    ApiErrors::FromRepository(call, configs.error);
                    return;
                }
                JsonValue configList = JsonValue::MakeArray();
                for (const VpnConfig &c : configs.value)
                    configList.Push(VpnJson::ConfigClient(c));
                content->Set("configs", std::move(configList));
                m_vpn.ListNoticesFor(ownerId, user.id, now, [this, call, etag, user, now, content](RepositoryResult<std::vector<VpnNotice>> &&notices) {
                    if (!notices.ok) {
                        ApiErrors::FromRepository(call, notices.error);
                        return;
                    }
                    JsonValue noticeList = JsonValue::MakeArray();
                    for (const VpnNotice &n : notices.value)
                        noticeList.Push(VpnJson::NoticeClient(n));
                    content->Set("notices", std::move(noticeList));
                    const std::string newTag = VpnJson::ETag(*content);

                    // the account part changes all the time (what is left): it is sent every time and is not part of the etag
                    m_context.userProfiles.ListDetailedByUser(user.id, [this, call, etag, user, now, content, newTag](RepositoryResult<std::vector<UserProfileDetail>> &&profiles) {
                        if (!profiles.ok) {
                            ApiErrors::FromRepository(call, profiles.error);
                            return;
                        }
                        m_context.sessions.CountActiveByUsers({user.id}, [call, etag, user, now, content, newTag, profiles](RepositoryResult<std::map<int64_t, int64_t>> &&online) {
                        JsonValue account = JsonValue::MakeObject();
                        account.Set("username", user.username);
                        account.Set("enable", user.enable);
                        account.Set("sharedUsers", user.sharedUsers);
                        account.Set("onlineSessions", online.ok && online.value.count(user.id) ? online.value.at(user.id) : static_cast<int64_t>(0));
                        JsonValue list = JsonValue::MakeArray();
                        for (const UserProfileDetail &p : profiles.value)
                            list.Push(ApiJson::FromUserProfile(p, now));
                        account.Set("profiles", std::move(list));

                        JsonValue data = JsonValue::MakeObject();
                        data.Set("etag", newTag);
                        data.Set("serverTime", now);
                        data.Set("account", std::move(account));
                        const bool changed = etag != newTag;
                        data.Set("changed", changed);
                        if (changed) {
                            data.Set("settings", content->Get("settings"));
                            data.Set("configs", content->Get("configs"));
                            data.Set("notices", content->Get("notices"));
                        }
                        call->Ok(std::move(data));
                        });
                    });
                });
            });
        });
    });
}

void VpnClientController::Seen(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 64);
    const std::string seller = in.OptionalString("seller", std::string(), 64);
    const JsonValue &ids = call->body.Get("ids");
    if (!in.Ok() || !ids.IsArray() || ids.Size() == 0 || ids.Size() > 100) {
        call->Fail(400, in.Ok() ? "'ids' must be a list of 1 to 100 notice ids" : in.Error(), "bad_request");
        return;
    }
    auto list = std::make_shared<std::vector<int64_t>>();
    for (size_t i = 0; i < ids.Size(); ++i) {
        if (!ids.At(i).IsInt()) {
            call->Fail(400, "'ids' must be a list of notice ids", "bad_request");
            return;
        }
        list->push_back(ids.At(i).AsInt());
    }
    m_authenticator.Authenticate(call, username, password, seller, [this, call, list](UserAuthenticator::Outcome outcome, const User &user, const std::string &error) {
        if (UserAuthenticator::AnswerFailure(call, outcome, error, true))
            return;
        CountRequest(call, user);
        m_vpn.MarkNoticesSeen(user.ownerId, user.id, *list, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("counted", result.value);
            call->Ok(std::move(data));
        });
    });
}

// The connections (RADIUS sessions) of the user, newest first, in pages: `before` is the `nextBefore` of the previous page.
void VpnClientController::Sessions(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 64);
    const std::string seller = in.OptionalString("seller", std::string(), 64);
    int64_t limit = in.OptionalInt("limit", 50, 1, 100);
    const int64_t before = in.OptionalInt("before", 0, 0, INT64_MAX);
    if (!in.Ok()) {
        call->Fail(400, in.Error(), "bad_request");
        return;
    }
    m_authenticator.Authenticate(call, username, password, seller, [this, call, limit, before](UserAuthenticator::Outcome outcome, const User &user, const std::string &error) {
        if (UserAuthenticator::AnswerFailure(call, outcome, error, true))
            return;
        CountRequest(call, user);
        // one row more than asked tells whether another page follows
        m_context.sessions.ListByUserBefore(user.ownerId, user.id, before, limit + 1, [call, limit](RepositoryResult<std::vector<SessionRecord>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            const int64_t now = static_cast<int64_t>(std::time(nullptr));
            JsonValue items = JsonValue::MakeArray();
            int64_t nextBefore = 0;
            const size_t count = std::min<size_t>(result.value.size(), static_cast<size_t>(limit));
            for (size_t i = 0; i < count; ++i) {
                const SessionRecord &s = result.value[i];
                const int64_t end = s.active ? now : (s.endedAt > 0 ? s.endedAt : s.lastUpdate);
                JsonValue item = JsonValue::MakeObject();
                item.Set("id", s.id);
                item.Set("active", s.active);
                item.Set("startedAt", s.startedAt);
                item.Set("endedAt", s.active ? static_cast<int64_t>(0) : s.endedAt);
                item.Set("durationSeconds", end > s.startedAt ? end - s.startedAt : static_cast<int64_t>(0));
                item.Set("framedIp", s.framedIp);
                item.Set("downloadBytes", s.downloadBytes);
                item.Set("uploadBytes", s.uploadBytes);
                item.Set("terminateCause", s.terminateCause);
                items.Push(std::move(item));
                nextBefore = s.id;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("serverTime", now);
            data.Set("sessions", std::move(items));
            data.Set("nextBefore", result.value.size() > count ? nextBefore : static_cast<int64_t>(0));   // 0 = the last page
            call->Ok(std::move(data));
        });
    });
}

// The end user changes its own password; the app then keeps the new one. The password is the RADIUS password too.
void VpnClientController::ChangePassword(const std::shared_ptr<ApiCall> &call)
{
    InputReader in(call->body);
    const std::string username = in.RequiredString("username", 1, 64);
    const std::string password = in.RequiredString("password", 1, 64);
    const std::string seller = in.OptionalString("seller", std::string(), 64);
    const std::string fresh = in.RequiredString("newPassword", 1, 256);
    if (!in.Ok()) {
        call->Fail(400, in.Error(), "bad_request");
        return;
    }
    // the current password is checked (and wrong tries are throttled) before the new one is judged
    m_authenticator.Authenticate(call, username, password, seller, [this, call, fresh](UserAuthenticator::Outcome outcome, const User &user, const std::string &error) {
        if (UserAuthenticator::AnswerFailure(call, outcome, error, true))
            return;
        CountRequest(call, user);
        if (!UserAuthenticator::ValidNewPassword(fresh)) {
            call->Fail(400, "The new password must have 4 to 64 characters", "weak_password");
            return;
        }
        UserAuthenticator::SetPassword(m_context, user, fresh, std::string(), [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            call->Ok();
        });
    });
}

} // namespace mikrobase
