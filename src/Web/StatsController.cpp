#include "StatsController.h"

#include <algorithm>
#include <ctime>
#include <mutex>

#include "ApiErrors.h"
#include "Repositories/MetricsRepository.h"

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

namespace {
// The graphs show at most ~288 points: the step grows with the range (a multiple of the saving interval).
int64_t StepFor(int64_t seconds, int64_t minimum)
{
    int64_t step = (seconds / 288 + minimum - 1) / minimum * minimum;
    return step < minimum ? minimum : step;
}
}

void StatsController::Register(ApiRouter &router)
{
    // GET /api/stats/radius?hours=24[&ownerId=N]  ->  {step, from, to, points: [{t, authRequests, authAccepts, authRejects, acctRequests,
    // badRequests, downloadBytes, uploadBytes}]}. The main owner sees all members (or one with ownerId), a member only its own routers.
    router.Get("/api/stats/radius", ApiRouter::Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.metrics) {
            call->Fail(503, "Statistics are not available");
            return;
        }
        const int64_t hours = std::min<int64_t>(std::max<int64_t>(call->QueryInt("hours", 24), 1), 24 * 3650);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const int64_t step = StepFor(hours * 3600, m_context.metrics->RadiusInterval());
        const int64_t to = (now / step + 1) * step;
        const int64_t from = to - (hours * 3600 / step + 1) * step;
        const int64_t ownerId = call->session->isMain ? call->QueryInt("ownerId", 0) : call->session->ownerId;
        m_context.metrics->QueryRadius(ownerId, from, to, step, [call, step, from, to](RepositoryResult<std::vector<RadiusPoint>> &&r) {
            if (!r.ok) {
                ApiErrors::FromRepository(call, r.error);
                return;
            }
            JsonValue points = JsonValue::MakeArray();
            for (const RadiusPoint &p : r.value) {
                JsonValue item = JsonValue::MakeObject();
                item.Set("t", p.t);
                item.Set("authRequests", p.counts.authRequests);
                item.Set("authAccepts", p.counts.authAccepts);
                item.Set("authRejects", p.counts.authRejects);
                item.Set("acctRequests", p.counts.acctRequests);
                item.Set("badRequests", p.counts.badRequests);
                item.Set("downloadBytes", p.counts.downloadBytes);
                item.Set("uploadBytes", p.counts.uploadBytes);
                points.Push(std::move(item));
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("step", step);
            data.Set("from", from);
            data.Set("to", to);
            data.Set("points", std::move(points));
            call->Ok(std::move(data));
        });
    });

    // GET /api/stats/server?hours=24 (main owner)  ->  {step, from, to, points: [{t, cpu, memUsed, memTotal, netRx, netTx, procCpu, procRss,
    // procRx, procTx}]}: cpu in percent (one decimal), network in bytes per second.
    router.Get("/api/stats/server", ApiRouter::Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.metrics) {
            call->Fail(503, "Statistics are not available");
            return;
        }
        const int64_t hours = std::min<int64_t>(std::max<int64_t>(call->QueryInt("hours", 1), 1), 24 * 365);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const int64_t step = StepFor(hours * 3600, m_context.metrics->ServerInterval());
        const int64_t to = (now / step + 1) * step;
        const int64_t from = to - (hours * 3600 / step + 1) * step;
        m_context.metrics->QueryServer(from, to, step, [call, step, from, to](RepositoryResult<std::vector<ServerPoint>> &&r) {
            if (!r.ok) {
                ApiErrors::FromRepository(call, r.error);
                return;
            }
            JsonValue points = JsonValue::MakeArray();
            for (const ServerPoint &p : r.value) {
                JsonValue item = JsonValue::MakeObject();
                item.Set("t", p.t);
                item.Set("cpu", p.cpuPermille / 10.0);
                item.Set("memUsed", p.memUsed);
                item.Set("memTotal", p.memTotal);
                item.Set("netRx", p.netRxPerSecond);
                item.Set("netTx", p.netTxPerSecond);
                item.Set("procCpu", p.procCpuPermille / 10.0);
                item.Set("procRss", p.procRss);
                item.Set("procRx", p.procRxPerSecond);
                item.Set("procTx", p.procTxPerSecond);
                points.Push(std::move(item));
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("step", step);
            data.Set("from", from);
            data.Set("to", to);
            data.Set("points", std::move(points));
            call->Ok(std::move(data));
        });
    });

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
