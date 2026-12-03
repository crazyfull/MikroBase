#include "LoginThrottle.h"

#include <ctime>

namespace mikrobase {

int64_t LoginThrottle::Now()
{
    return static_cast<int64_t>(std::time(nullptr));
}

std::string LoginThrottle::MakeKey(const std::string &clientIp, const std::string &username)
{
    return clientIp + "|" + username;
}

bool LoginThrottle::IsBlocked(const std::string &key)
{
    const int64_t now = Now();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_entries.find(key);
    return it != m_entries.end() && it->second.blockedUntil > now;
}

void LoginThrottle::Failure(const std::string &key)
{
    const int64_t now = Now();
    std::lock_guard<std::mutex> lock(m_mutex);

    if (now - m_lastPrune > 60) {
        m_lastPrune = now;
        for (auto it = m_entries.begin(); it != m_entries.end();) {
            if (it->second.blockedUntil <= now && now - it->second.first > m_window)
                it = m_entries.erase(it);
            else
                ++it;
        }
    }

    Entry &entry = m_entries[key];
    if (entry.failures == 0 || now - entry.first > m_window) {
        entry.failures = 0;
        entry.first = now;
    }
    if (++entry.failures >= m_maxFailures) {
        entry.blockedUntil = now + m_block;
        entry.failures = 0;
    }
}

void LoginThrottle::Success(const std::string &key)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_entries.erase(key);
}

} // namespace mikrobase
