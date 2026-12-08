#include "ExpiryMonitor.h"

#include <ctime>

namespace mikrobase {

void ExpiryMonitor::Start()
{
    if (m_timer >= 0)
        return;
    const int interval = m_context.settings.monitorSeconds > 0 ? m_context.settings.monitorSeconds : 10;
    m_timer = m_context.reactor->addTimer(interval * 1000, [this] { Tick(); });
}

void ExpiryMonitor::Stop()
{
    if (m_timer >= 0) {
        m_context.reactor->removeTimer(m_timer);
        m_timer = -1;
    }
}

void ExpiryMonitor::FlushTraffic()
{
    if (!m_context.owners)
        return;
    OwnerRepository::TrafficDeltas deltas;
    deltas.swap(m_context.pendingTraffic);
    // a single short transaction-free batch: one UPDATE per member that had traffic, plus the period bookkeeping
    m_context.owners->FlushTraffic(deltas, [this, deltas](RepositoryResult<int64_t> &&result) {
        if (result.ok)
            return;
        m_context.Post([this, deltas] {         // not saved: keep the bytes for the next round
            for (const auto &entry : deltas)
                m_context.AddTraffic(entry.first, entry.second.first, entry.second.second, false);
        });
    });
}

void ExpiryMonitor::FlushStats()
{
    for (const RouterStats &stats : m_context.routerStats.TakeChanged())
        m_context.routers.SaveStats(stats, [](RepositoryResult<int64_t> &&) {});
}

// The history of the dashboard: the counts of the last minute and one look at the server, every 60 seconds.
void ExpiryMonitor::SaveHistory(int64_t now)
{
    if (!m_context.metrics)
        return;
    std::map<int64_t, RadiusCounts> window = m_context.routerStats.TakeWindow();
    if (!window.empty()) {
        const int64_t bucket = now / MetricsRepository::kBucketSeconds * MetricsRepository::kBucketSeconds;
        m_context.metrics->SaveRadius(bucket, window, [](RepositoryResult<int64_t> &&) {});
    }
    ServerSample sample;
    if (m_sampler.Sample(sample))
        m_context.metrics->SaveServer(sample, [](RepositoryResult<int64_t> &&) {});
}

void ExpiryMonitor::Tick()
{
    const int64_t now = static_cast<int64_t>(std::time(nullptr));

    std::vector<std::pair<OnlineSession *, std::string>> due;
    for (OnlineSession *session : m_context.table.All()) {
        std::string cause;
        if (session->MustEnd(now, cause))
            due.emplace_back(session, cause);
    }
    // a finished profile moves the user to the next waiting one (no disconnect) or ends the session
    for (auto &entry : due)
        m_switcher.Finished(*entry.first, entry.second);

    // marks finished profiles of users that are offline too
    if (now - m_lastExpire >= 60) {
        m_lastExpire = now;
        m_context.userProfiles.ExpireFinished(now, [](RepositoryResult<int64_t> &&) {});
    }

    for (SessionTable::Killed &killed : m_context.table.PruneKilled(now))
        if (!killed.rowClosed)
            m_terminator.CloseRow(killed.session, killed.cause);

    // the counters of the routers are saved every 30 seconds
    if (now - m_lastFlush >= 30) {
        m_lastFlush = now;
        FlushStats();
    }

    if (now - m_lastHistory >= 60) {
        m_lastHistory = now;
        SaveHistory(now);
    }

    // the traffic of the members is saved every 10 minutes
    if (now - m_lastTrafficFlush >= 600) {
        m_lastTrafficFlush = now;
        FlushTraffic();
    }

    // once an hour
    if (m_context.metrics && now - m_lastPrune >= 3600) {
        m_lastPrune = now;
        m_context.metrics->PruneFromSettings([](RepositoryResult<int64_t> &&) {});
    }
    if (m_context.settings.sessionKeepSeconds > 0 && now - m_lastCleanup >= 3600) {
        m_lastCleanup = now;
        m_context.sessions.DeleteEndedBefore(now - m_context.settings.sessionKeepSeconds, [](RepositoryResult<int64_t> &&) {});
    }
    // automatic clean-up of long expired users (each owner chooses its number of days; 0 = off)
    if (now - m_lastUserClean >= 3600) {
        m_lastUserClean = now;
        m_context.users.DeleteExpiredUsersAuto([](RepositoryResult<int64_t> &&) {});
    }
}

} // namespace mikrobase
