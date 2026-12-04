#include "ProfileController.h"

#include <cctype>
#include <cstring>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

bool ProfileController::Read(const std::shared_ptr<ApiCall> &call, Profile &profile, bool creating)
{
    InputReader in(call->body);
    if (creating || in.Has("name"))
        profile.name = in.RequiredString("name", 1, 64);
    profile.nameForUsers = in.OptionalString("nameForUsers", profile.nameForUsers.empty() ? profile.name : profile.nameForUsers, 128);
    const int64_t tenYears = 10ll * 365 * 24 * 3600;
    const int64_t petabyte = 1ll << 50;
    profile.validitySeconds = in.OptionalInt("validitySeconds", profile.validitySeconds, 0, tenYears);
    profile.downloadLimit = in.OptionalInt("downloadLimit", profile.downloadLimit, 0, petabyte);
    profile.uploadLimit = in.OptionalInt("uploadLimit", profile.uploadLimit, 0, petabyte);
    profile.totalLimit = in.OptionalInt("totalLimit", profile.totalLimit, 0, petabyte);
    profile.rateLimit = in.OptionalString("rateLimit", profile.rateLimit, 128);
    // the speed of both directions: "rateUpload" / "rateDownload" such as "512k" or "5M" (empty = no limit)
    if (in.Has("rateUpload") || in.Has("rateDownload")) {
        std::string up = in.OptionalString("rateUpload", std::string(), 16);
        std::string down = in.OptionalString("rateDownload", std::string(), 16);
        auto valid = [](const std::string &text) {
            if (text.empty())
                return true;
            size_t i = 0;
            while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])))
                ++i;
            return i > 0 && i >= text.size() - 1 && (i == text.size() || std::strchr("kKmMgG", text[i]) != nullptr);
        };
        if (!valid(up) || !valid(down)) {
            call->Fail(400, "A speed is a number with an optional k, M or G, for example 512k or 5M");
            return false;
        }
        profile.rateLimit = (up.empty() && down.empty()) ? std::string() : (up.empty() ? "0" : up) + "/" + (down.empty() ? "0" : down);
    }
    const std::string startWith = in.OptionalString("startWith", StartWithName(profile.startWith), 16);
    if (in.Ok() && startWith != "assigned" && startWith != "first-auth") {
        call->Fail(400, "'startWith' must be 'assigned' or 'first-auth'");
        return false;
    }
    profile.startWith = ParseStartWith(startWith);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return false;
    }
    return true;
}

void ProfileController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/profiles", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.profiles.List(call->session->ownerId, [call](RepositoryResult<std::vector<Profile>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue items = JsonValue::MakeArray();
            for (const Profile &profile : result.value)
                items.Push(ApiJson::FromProfile(profile));
            call->Ok(std::move(items));
        });
    });

    router.Post("/api/profiles", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        Profile profile;
        profile.ownerId = call->session->ownerId;
        if (!Read(call, profile, true))
            return;
        m_context.profiles.Create(profile, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error, "A profile with this name already exists");
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("id", result.value);
            call->Ok(std::move(data), 201);
        });
    });

    router.Put("/api/profiles/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.profiles.FindById(call->session->ownerId, id, [this, call](RepositoryResult<std::optional<Profile>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such profile");
                return;
            }
            Profile profile = *found.value;
            if (!Read(call, profile, false))
                return;
            m_context.profiles.Update(profile, [call](RepositoryResult<int64_t> &&result) {
                if (!result.ok) {
                    ApiErrors::FromRepository(call, result.error, "A profile with this name already exists");
                    return;
                }
                call->Ok();
            });
        });
    });

    router.Delete("/api/profiles/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.profiles.Delete(call->session->ownerId, id, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            if (result.value == 0) {
                call->Fail(404, "No such profile");
                return;
            }
            call->Ok();
        });
    });
}

} // namespace mikrobase
