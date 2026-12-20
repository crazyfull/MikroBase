#include "ExpiryMonitor.h"

#include <ctime>

namespace mikrobase {

void ExpiryMonitor::Start()
{
    if (m_timer >= 0)
        return;
    const int interval = m_context.settings.monitorSeconds > 0 ? m_context.settings.monitorSeconds : 10;
    m_timer = m_context.reactor->addTimer(interval * 1000, [this] { Tick(); });
    if (m_context.metrics)
        m_historyTimer = m_context.reactor->addTimer(1000, [this] { HistoryTick(); });
}

void ExpiryMonitor::Stop()
{
    if (m_timer >= 0) {
        m_context.reactor->removeTimer(m_timer);
        m_timer = -1;
    }
    if (m_historyTimer >= 0) {
        m_context.reactor->removeTimer(m_historyTimer);
        m_historyTimer = -1;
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

// The history of the dashboard. The counts and the samples are collected in memory (the period and the sampling
// interval are settings, down to one second) and written in one batch every 30 seconds, so a short interval
// costs memory and a few more rows, not a database write per second.
void ExpiryMonitor::HistoryTick()
{
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    const int64_t period = m_context.metrics->RadiusInterval();
    const int64_t bucket = now / period * period;
    if (m_windowBucket == 0)
        m_windowBucket = bucket;
    if (bucket != m_windowBucket) {
        std::map<int64_t, RadiusCounts> window = m_context.routerStats.TakeWindow();
        if (!window.empty())
            m_pendingRadius.emplace_back(m_windowBucket, std::move(window));
        m_windowBucket = bucket;
    }
    if (now - m_lastSample >= m_context.metrics->ServerInterval()) {
        m_lastSample = now;
        ServerSample sample;
        if (m_sampler.Sample(sample))
            m_pendingServer.push_back(sample);
    }
    if (now - m_lastHistorySave >= 30) {
        m_lastHistorySave = now;
        FlushHistory();
    }
}

void ExpiryMonitor::FlushHistory()
{
    m_context.metrics->FlushClients();
    if (!m_pendingRadius.empty()) {
        MetricsRepository::RadiusBatch batch;
        batch.swap(m_pendingRadius);
        m_context.metrics->SaveRadiusBatch(batch, [](RepositoryResult<int64_t> &&) {});
    }
    if (!m_pendingServer.empty()) {
        std::vector<ServerSample> samples;
        samples.swap(m_pendingServer);
        m_context.metrics->SaveServerBatch(samples, [](RepositoryResult<int64_t> &&) {});
    }
}

void ExpiryMonitor::SaveHistory(int64_t now)
{
    if (!m_context.metrics)
        return;
    std::map<int64_t, RadiusCounts> window = m_context.routerStats.TakeWindow();
    if (!window.empty()) {
        const int64_t period = m_context.metrics->RadiusInterval();
        m_pendingRadius.emplace_back(m_windowBucket ? m_windowBucket : now / period * period, std::move(window));
    }
    ServerSample sample;
    if (m_sampler.Sample(sample))
        m_pendingServer.push_back(sample);
    FlushHistory();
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
