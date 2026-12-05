#include "SessionTable.h"

#include <algorithm>

namespace mikrobase {

static std::string MakeKey(int64_t routerId, const std::string &acctSessionId)
{
    return std::to_string(routerId) + "|" + acctSessionId;
}

OnlineSession &SessionTable::Add(OnlineSession session)
{
    if (session.router)
        Remove(session.router->id, session.acctSessionId);
    session.sequence = m_nextSequence++;
    const std::string key = session.Key();
    auto stored = std::make_unique<OnlineSession>(std::move(session));
    OnlineSession *raw = stored.get();
    m_byUser[raw->userId].push_back(raw);
    m_sessions[key] = std::move(stored);
    return *raw;
}

OnlineSession *SessionTable::Find(int64_t routerId, const std::string &acctSessionId)
{
    auto it = m_sessions.find(MakeKey(routerId, acctSessionId));
    return it == m_sessions.end() ? nullptr : it->second.get();
}

bool SessionTable::Remove(int64_t routerId, const std::string &acctSessionId, OnlineSession *removed)
{
    auto it = m_sessions.find(MakeKey(routerId, acctSessionId));
    if (it == m_sessions.end())
        return false;
    OnlineSession *raw = it->second.get();
    auto user = m_byUser.find(raw->userId);
    if (user != m_byUser.end()) {
        auto &list = user->second;
        list.erase(std::remove(list.begin(), list.end(), raw), list.end());
        if (list.empty())
            m_byUser.erase(user);
    }
    if (removed)
        *removed = std::move(*raw);
    m_sessions.erase(it);
    return true;
}

size_t SessionTable::CountByUser(int64_t userId) const
{
    auto it = m_byUser.find(userId);
    return it == m_byUser.end() ? 0 : it->second.size();
}

std::vector<OnlineSession *> SessionTable::ByUser(int64_t userId)
{
    std::vector<OnlineSession *> list;
    auto it = m_byUser.find(userId);
    if (it != m_byUser.end())
        list = it->second;
    std::sort(list.begin(), list.end(), [](const OnlineSession *a, const OnlineSession *b) {
        return a->startedAt != b->startedAt ? a->startedAt < b->startedAt : a->sequence < b->sequence;
    });
    return list;
}

std::vector<OnlineSession *> SessionTable::All()
{
    std::vector<OnlineSession *> list;
    list.reserve(m_sessions.size());
    for (auto &entry : m_sessions)
        list.push_back(entry.second.get());
    return list;
}

void SessionTable::AddKilled(OnlineSession session, const std::string &cause, int64_t until, bool rowClosed)
{
    Killed killed;
    killed.cause = cause;
    killed.until = until;
    killed.rowClosed = rowClosed;
    const std::string key = session.Key();
    killed.session = std::move(session);
    m_killed[key] = std::move(killed);
}

SessionTable::Killed *SessionTable::FindKilled(int64_t routerId, const std::string &acctSessionId)
{
    auto it = m_killed.find(MakeKey(routerId, acctSessionId));
    return it == m_killed.end() ? nullptr : &it->second;
}

bool SessionTable::RemoveKilled(int64_t routerId, const std::string &acctSessionId, Killed *removed)
{
    auto it = m_killed.find(MakeKey(routerId, acctSessionId));
    if (it == m_killed.end())
        return false;
    if (removed)
        *removed = std::move(it->second);
    m_killed.erase(it);
    return true;
}

std::vector<SessionTable::Killed> SessionTable::PruneKilled(int64_t now)
{
    std::vector<Killed> expired;
    for (auto it = m_killed.begin(); it != m_killed.end();) {
        if (it->second.until <= now) {
            expired.push_back(std::move(it->second));
            it = m_killed.erase(it);
        } else {
            ++it;
        }
    }
    return expired;
}

} // namespace mikrobase
