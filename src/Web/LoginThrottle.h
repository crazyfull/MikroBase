#ifndef MIKROBASE_LOGINTHROTTLE_H
#define MIKROBASE_LOGINTHROTTLE_H

#include <mutex>
#include <string>
#include <unordered_map>

namespace mikrobase {

// Slows down password guessing: after maxFailures wrong logins of the same key (client address + user name) within
// windowSeconds the key is blocked for blockSeconds. A good login clears the key. Thread safe.
class LoginThrottle
{
public:
    LoginThrottle(int maxFailures = 5, int windowSeconds = 600, int blockSeconds = 300)
        : m_maxFailures(maxFailures), m_window(windowSeconds), m_block(blockSeconds)
    {
    }

    static std::string MakeKey(const std::string &clientIp, const std::string &username);

    bool IsBlocked(const std::string &key);
    void Failure(const std::string &key);
    void Success(const std::string &key);

private:
    struct Entry
    {
        int failures = 0;
        int64_t first = 0;
        int64_t blockedUntil = 0;
    };

    static int64_t Now();

    std::mutex m_mutex;
    std::unordered_map<std::string, Entry> m_entries;
    int m_maxFailures;
    int m_window;
    int m_block;
    int64_t m_lastPrune = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_LOGINTHROTTLE_H
