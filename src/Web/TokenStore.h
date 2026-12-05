#ifndef MIKROBASE_TOKENSTORE_H
#define MIKROBASE_TOKENSTORE_H

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include "WebSession.h"

namespace mikrobase {

// Server side sessions of a panel: a random 256-bit token (the cookie value) maps to a WebSession.
// A session that is used lives on (sliding expiry); an unused one ends after ttlSeconds. Thread safe.
class TokenStore
{
public:
    explicit TokenStore(int64_t ttlSeconds = 7 * 24 * 3600) : m_ttl(ttlSeconds) {}

    // Returns the new token (64 hex characters), or an empty string when no random data could be read.
    std::string Create(WebSession session);
    // The session of the token (and extends it), or nothing when it is unknown or over.
    std::optional<WebSession> Find(const std::string &token);
    void Remove(const std::string &token);
    // Ends every session of the owner / user, except the one of keepToken (after a password change).
    void RemoveOwner(int64_t ownerId, const std::string &keepToken = std::string());
    // every sign-in of the end users of an owner
    void RemoveUsersOfOwner(int64_t ownerId);
    void RemoveUser(int64_t userId, const std::string &keepToken = std::string());
    size_t Size() const;
    int64_t TtlSeconds() const { return m_ttl; }
    void SetTtl(int64_t seconds) { m_ttl = seconds; }

private:
    static int64_t Now();
    void PruneLocked(int64_t now);

    mutable std::mutex m_mutex;
    std::unordered_map<std::string, WebSession> m_sessions;
    std::atomic<int64_t> m_ttl;
    int64_t m_lastPrune = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_TOKENSTORE_H
