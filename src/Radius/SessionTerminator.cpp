#include "SessionTerminator.h"

#include <ctime>

namespace mikrobase {

void SessionTerminator::Kill(OnlineSession &session, const std::string &cause)
{
    const int64_t routerId = session.router ? session.router->id : 0;
    OnlineSession copy;
    if (!m_context.table.Remove(routerId, session.acctSessionId, &copy))
        return;     // 'session' is gone now: it must not be used again

    m_context.disconnect.Disconnect(copy);
    // The session leaves the online list of the panel at once: its history row is closed now, not when the router
    // answers (a router that never sends Stop would leave a zombie row). Late bytes are still charged to the profile.
    CloseRow(copy, cause);
    const int64_t until = static_cast<int64_t>(std::time(nullptr)) + m_context.settings.killedKeepSeconds;
    m_context.table.AddKilled(std::move(copy), cause, until, true);
}

bool SessionTerminator::Kill(int64_t routerId, const std::string &acctSessionId, const std::string &cause)
{
    OnlineSession *session = m_context.table.Find(routerId, acctSessionId);
    if (!session)
        return false;
    Kill(*session, cause);
    return true;
}

size_t SessionTerminator::KillUser(int64_t userId, const std::string &cause)
{
    std::vector<OnlineSession *> list = m_context.table.ByUser(userId);
    std::vector<std::pair<int64_t, std::string>> keys;
    for (OnlineSession *session : list)
        keys.emplace_back(session->router ? session->router->id : 0, session->acctSessionId);
    for (const auto &key : keys)
        Kill(key.first, key.second, cause);
    return keys.size();
}

size_t SessionTerminator::KillOwner(int64_t ownerId, const std::string &cause)
{
    std::vector<std::pair<int64_t, std::string>> keys;
    for (OnlineSession *session : m_context.table.All()) {
        if (session->ownerId == ownerId)
            keys.emplace_back(session->router ? session->router->id : 0, session->acctSessionId);
    }
    for (const auto &key : keys)
        Kill(key.first, key.second, cause);
    return keys.size();
}

void SessionTerminator::CloseRow(const OnlineSession &session, const std::string &cause)
{
    if (!session.router)
        return;
    const int64_t userId = session.userId;
    const int64_t seconds = static_cast<int64_t>(std::time(nullptr)) - session.startedAt;
    const int64_t keep = m_context.settings.maxSessionsPerUser;
    m_context.sessions.Close(session.router->id, session.acctSessionId, session.downloadTotal, session.uploadTotal, cause,
                             [this, userId, seconds, keep](RepositoryResult<int64_t> &&) {
                                 // the history of a user is a ring: only the newest sessions are kept
                                 if (keep > 0)
                                     m_context.sessions.TrimUser(userId, keep, [](RepositoryResult<int64_t> &&) {});
                             });
    if (seconds > 0)
        m_context.users.AddUptime(userId, seconds, [](RepositoryResult<int64_t> &&) {});
}

} // namespace mikrobase
