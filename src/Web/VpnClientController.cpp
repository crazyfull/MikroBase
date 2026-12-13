#include "VpnClientController.h"

#include <ctime>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"
#include "VpnJson.h"

namespace mikrobase {

void VpnClientController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;
    router.Post("/api/client/v1/sync", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { Sync(call); });
    router.Post("/api/client/v1/notices/seen", Access::Public, [this](const std::shared_ptr<ApiCall> &call) { Seen(call); });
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
                    m_context.userProfiles.ListDetailedByUser(user.id, [call, etag, user, now, content, newTag](RepositoryResult<std::vector<UserProfileDetail>> &&profiles) {
                        if (!profiles.ok) {
                            ApiErrors::FromRepository(call, profiles.error);
                            return;
                        }
                        JsonValue account = JsonValue::MakeObject();
                        account.Set("username", user.username);
                        account.Set("enable", user.enable);
                        account.Set("sharedUsers", user.sharedUsers);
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

} // namespace mikrobase
