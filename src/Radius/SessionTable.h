#ifndef MIKROBASE_SESSIONTABLE_H
#define MIKROBASE_SESSIONTABLE_H

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "OnlineSession.h"

namespace mikrobase {

// The online sessions in memory. Not thread safe on purpose: only the reactor thread touches it.
// A session that MikroBase ended itself (Disconnect-Request) leaves the list at once, so it stops counting for
// shared_users, but it stays in a "killed" list until the router's Stop arrives (its last bytes are still charged)
// or the time is over.
class SessionTable
{
public:
    struct Killed
    {
        OnlineSession session;
        std::string cause;
        int64_t until = 0;
        bool rowClosed = false;     // the history row was closed at kill time (only late bytes are still charged)
    };

    // Adds the session (an old one with the same key is replaced). The reference stays valid until Remove().
    OnlineSession &Add(OnlineSession session);
    OnlineSession *Find(int64_t routerId, const std::string &acctSessionId);
    bool Remove(int64_t routerId, const std::string &acctSessionId, OnlineSession *removed = nullptr);

    size_t Size() const { return m_sessions.size(); }
    size_t CountByUser(int64_t userId) const;
    // Sessions of the user, the oldest first.
    std::vector<OnlineSession *> ByUser(int64_t userId);
    std::vector<OnlineSession *> All();

    void AddKilled(OnlineSession session, const std::string &cause, int64_t until, bool rowClosed = false);
    Killed *FindKilled(int64_t routerId, const std::string &acctSessionId);
    bool RemoveKilled(int64_t routerId, const std::string &acctSessionId, Killed *removed = nullptr);
    // Takes out the killed entries whose time is over.
    std::vector<Killed> PruneKilled(int64_t now);

private:
    std::unordered_map<std::string, std::unique_ptr<OnlineSession>> m_sessions;
    std::unordered_map<int64_t, std::vector<OnlineSession *>> m_byUser;
    std::unordered_map<std::string, Killed> m_killed;
    uint64_t m_nextSequence = 1;
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONTABLE_H
