#ifndef MIKROBASE_ROUTERSTATSREGISTRY_H
#define MIKROBASE_ROUTERSTATSREGISTRY_H

#include <ctime>
#include <map>
#include <mutex>
#include <set>
#include <vector>

#include "Models/RouterStats.h"

namespace mikrobase {

// The counters of all routers. Counted on the reactor thread, read by the web API, saved by the ExpiryMonitor.
// Thread safe.
class RouterStatsRegistry
{
public:
    enum class Counter { AuthRequest, AuthAccept, AuthReject, AcctRequest, BadRequest };

    void Count(int64_t routerId, Counter counter)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        RouterStats &stats = Entry(routerId);
        switch (counter) {
        case Counter::AuthRequest: ++stats.authRequests; break;
        case Counter::AuthAccept: ++stats.authAccepts; break;
        case Counter::AuthReject: ++stats.authRejects; break;
        case Counter::AcctRequest: ++stats.acctRequests; break;
        case Counter::BadRequest: ++stats.badRequests; break;
        }
        m_dirty.insert(routerId);
    }

    RouterStats Get(int64_t routerId) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_stats.find(routerId);
        if (it != m_stats.end())
            return it->second;
        RouterStats empty;
        empty.routerId = routerId;
        return empty;
    }

    // routerId 0 = every router
    void Reset(int64_t routerId)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        for (auto &item : m_stats) {
            if (routerId == 0 || item.first == routerId) {
                item.second = RouterStats();
                item.second.routerId = item.first;
                item.second.resetAt = now;
                m_dirty.insert(item.first);
            }
        }
        if (routerId != 0 && m_stats.find(routerId) == m_stats.end()) {
            RouterStats &stats = Entry(routerId);
            stats.resetAt = now;
            m_dirty.insert(routerId);
        }
    }

    void Load(const std::vector<RouterStats> &rows)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const RouterStats &row : rows)
            m_stats[row.routerId] = row;
    }

    // The rows that changed since the last call (to be saved).
    std::vector<RouterStats> TakeChanged()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<RouterStats> rows;
        for (int64_t id : m_dirty)
            rows.push_back(m_stats[id]);
        m_dirty.clear();
        return rows;
    }

private:
    RouterStats &Entry(int64_t routerId)
    {
        RouterStats &stats = m_stats[routerId];
        stats.routerId = routerId;
        return stats;
    }

    mutable std::mutex m_mutex;
    std::map<int64_t, RouterStats> m_stats;
    std::set<int64_t> m_dirty;
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTERSTATSREGISTRY_H
