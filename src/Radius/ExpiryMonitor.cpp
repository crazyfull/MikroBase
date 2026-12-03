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

void ExpiryMonitor::Tick()
{
    const int64_t now = static_cast<int64_t>(std::time(nullptr));

    std::vector<std::pair<OnlineSession *, std::string>> due;
    for (OnlineSession *session : m_context.table.All()) {
        std::string cause;
        if (session->MustEnd(now, cause))
            due.emplace_back(session, cause);
    }
    bool anyExpired = false;
    for (auto &entry : due) {
        if (entry.second == "Session-Timeout")
            anyExpired = true;
        m_terminator.Kill(*entry.first, entry.second);
    }
    if (anyExpired)
        m_context.userProfiles.ExpireDue(now, [](RepositoryResult<int64_t> &&) {});

    for (SessionTable::Killed &killed : m_context.table.PruneKilled(now))
        m_terminator.CloseRow(killed.session, killed.cause);

    // once an hour
    if (m_context.settings.sessionKeepSeconds > 0 && now - m_lastCleanup >= 3600) {
        m_lastCleanup = now;
        m_context.sessions.DeleteEndedBefore(now - m_context.settings.sessionKeepSeconds, [](RepositoryResult<int64_t> &&) {});
    }
}

} // namespace mikrobase
