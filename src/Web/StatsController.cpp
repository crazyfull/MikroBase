#include "StatsController.h"

#include <algorithm>
#include <ctime>
#include <map>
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

    // GET /api/stats/clients?hours=24&by=app|os|platform|core[&ownerId=N]  ->  {step, from, to, by, total, times: [t], series: [{name, total,
    // values: [requests per time]}]}: the requests of the app API per kind of client. At most 8 series, the rest is "Other" (the number of
    // requests only counts users that signed in). The main owner sees all members (or one), a member only its own customers.
    router.Get("/api/stats/clients", ApiRouter::Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.metrics) {
            call->Fail(503, "Statistics are not available");
            return;
        }
        std::string by = call->Query("by");
        if (by.empty())
            by = "app";
        if (by != "app" && by != "os" && by != "platform" && by != "core") {
            call->Fail(400, "'by' must be app, os, platform or core");
            return;
        }
        const int64_t hours = std::min<int64_t>(std::max<int64_t>(call->QueryInt("hours", 24), 1), 24 * 3650);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        const int64_t step = StepFor(hours * 3600, kClientStatsBucket);
        const int64_t to = (now / step + 1) * step;
        const int64_t from = to - (hours * 3600 / step + 1) * step;
        const int64_t ownerId = call->session->isMain ? call->QueryInt("ownerId", 0) : call->session->ownerId;
        m_context.metrics->QueryClients(ownerId, from, to, step, [call, by, step, from, to](RepositoryResult<std::vector<ClientRow>> &&r) {
            if (!r.ok) {
                ApiErrors::FromRepository(call, r.error);
                return;
            }
            const size_t slots = static_cast<size_t>((to - from) / step);
            std::map<std::string, std::vector<int64_t>> byName;
            std::map<std::string, int64_t> totals;
            int64_t total = 0;
            for (const ClientRow &row : r.value) {
                const std::string &value = by == "os" ? row.info.osVersion : by == "platform" ? row.info.platform
                                         : by == "core" ? row.info.coreVersion : row.info.appVersion;
                const std::string name = value.empty() ? "unknown" : value;
                const int64_t slot = (row.bucket - from) / step;
                if (slot < 0 || static_cast<size_t>(slot) >= slots)
                    continue;
                std::vector<int64_t> &values = byName[name];
                values.resize(slots, 0);
                values[static_cast<size_t>(slot)] += row.requests;
                totals[name] += row.requests;
                total += row.requests;
            }
            std::vector<std::pair<std::string, int64_t>> order(totals.begin(), totals.end());
            std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
            constexpr size_t kTop = 8;
            JsonValue series = JsonValue::MakeArray();
            std::vector<int64_t> other(slots, 0);
            int64_t otherTotal = 0;
            for (size_t i = 0; i < order.size(); ++i) {
                const std::vector<int64_t> &values = byName[order[i].first];
                if (i < kTop) {
                    JsonValue item = JsonValue::MakeObject();
                    item.Set("name", order[i].first);
                    item.Set("total", order[i].second);
                    JsonValue list = JsonValue::MakeArray();
                    for (int64_t v : values)
                        list.Push(v);
                    item.Set("values", std::move(list));
                    series.Push(std::move(item));
                } else {
                    for (size_t k = 0; k < slots; ++k)
                        other[k] += values[k];
                    otherTotal += order[i].second;
                }
            }
            if (otherTotal > 0) {
                JsonValue item = JsonValue::MakeObject();
                item.Set("name", "Other");
                item.Set("total", otherTotal);
                JsonValue list = JsonValue::MakeArray();
                for (int64_t v : other)
                    list.Push(v);
                item.Set("values", std::move(list));
                series.Push(std::move(item));
            }
            JsonValue times = JsonValue::MakeArray();
            for (size_t k = 0; k < slots; ++k)
                times.Push(from + static_cast<int64_t>(k) * step);
            JsonValue data = JsonValue::MakeObject();
            data.Set("step", step);
            data.Set("from", from);
            data.Set("to", to);
            data.Set("by", by);
            data.Set("total", total);
            data.Set("times", std::move(times));
            data.Set("series", std::move(series));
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
