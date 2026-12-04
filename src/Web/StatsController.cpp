#include "StatsController.h"

#include <ctime>
#include <mutex>

#include "ApiErrors.h"

namespace mikrobase {

namespace {
// Collects the four answers; the reply goes out when the last one is in.
struct Gathering
{
    std::mutex mutex;
    int pending = 5;
    bool failed = false;
    std::string error;
    int64_t users2 = 0, users = 0, online = 0, routers = 0, profiles = 0;
    UserProfileRepository::UserStatusCounts status;
};

void Finish(const std::shared_ptr<ApiCall> &call, const std::shared_ptr<Gathering> &g, const RepositoryResult<int64_t> &part, int64_t Gathering::*field)
{
    std::lock_guard<std::mutex> lock(g->mutex);
    if (part.ok)
        (*g).*field = part.value;
    else if (!g->failed) {
        g->failed = true;
        g->error = part.error;
    }
    if (--g->pending > 0)
        return;
    if (g->failed) {
        ApiErrors::FromRepository(call, g->error);
        return;
    }
    JsonValue data = JsonValue::MakeObject();
    data.Set("users", g->users);
    data.Set("online", g->online);
    data.Set("routers", g->routers);
    data.Set("profiles", g->profiles);
    auto group = [](const UserProfileRepository::UserStatusCounts::Group &item) {
        JsonValue json = JsonValue::MakeObject();
        json.Set("count", item.count);
        json.Set("download", item.download);
        json.Set("upload", item.upload);
        return json;
    };
    data.Set("active", group(g->status.active));
    data.Set("unused", group(g->status.unused));
    data.Set("expired", group(g->status.expired));
    data.Set("noProfile", group(g->status.noProfile));
    data.Set("disabled", g->status.disabled);
    call->Ok(std::move(data));
}
}

void StatsController::Register(ApiRouter &router)
{
    router.Get("/api/stats", ApiRouter::Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        const int64_t ownerId = call->session->ownerId;
        auto g = std::make_shared<Gathering>();
        m_context.users.Count(ownerId, [call, g](RepositoryResult<int64_t> &&r) { Finish(call, g, r, &Gathering::users); });
        m_context.sessions.CountActiveByOwner(ownerId, [call, g](RepositoryResult<int64_t> &&r) { Finish(call, g, r, &Gathering::online); });
        m_context.routers.ListByOwner(ownerId, [call, g](RepositoryResult<std::vector<Router>> &&r) {
            Finish(call, g, r.ok ? RepositoryResult<int64_t>::Success(static_cast<int64_t>(r.value.size())) : RepositoryResult<int64_t>::Failure(r.error),
                   &Gathering::routers);
        });
        m_context.userProfiles.StatusCounts(ownerId, static_cast<int64_t>(std::time(nullptr)), [call, g](RepositoryResult<UserProfileRepository::UserStatusCounts> &&r) {
            if (r.ok) {
                std::lock_guard<std::mutex> lock(g->mutex);
                g->status = r.value;
            }
            Finish(call, g, r.ok ? RepositoryResult<int64_t>::Success(0) : RepositoryResult<int64_t>::Failure(r.error), &Gathering::users2);
        });
        m_context.profiles.List(ownerId, [call, g](RepositoryResult<std::vector<Profile>> &&r) {
            Finish(call, g, r.ok ? RepositoryResult<int64_t>::Success(static_cast<int64_t>(r.value.size())) : RepositoryResult<int64_t>::Failure(r.error),
                   &Gathering::profiles);
        });
    });
}

} // namespace mikrobase
