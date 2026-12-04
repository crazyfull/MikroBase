#include "TokenStore.h"

#include <ctime>
#include <openssl/rand.h>

namespace mikrobase {

int64_t TokenStore::Now()
{
    return static_cast<int64_t>(std::time(nullptr));
}

std::string TokenStore::Create(WebSession session)
{
    unsigned char bytes[32];
    if (RAND_bytes(bytes, sizeof(bytes)) != 1)
        return std::string();
    static const char digits[] = "0123456789abcdef";
    std::string token;
    token.reserve(64);
    for (unsigned char byte : bytes) {
        token.push_back(digits[byte >> 4]);
        token.push_back(digits[byte & 15]);
    }

    const int64_t now = Now();
    session.expiresAt = now + m_ttl;
    std::lock_guard<std::mutex> lock(m_mutex);
    PruneLocked(now);
    m_sessions[token] = std::move(session);
    return token;
}

std::optional<WebSession> TokenStore::Find(const std::string &token)
{
    if (token.size() != 64)
        return std::nullopt;
    const int64_t now = Now();
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_sessions.find(token);
    if (it == m_sessions.end())
        return std::nullopt;
    if (it->second.expiresAt <= now) {
        m_sessions.erase(it);
        return std::nullopt;
    }
    it->second.expiresAt = now + m_ttl;
    return it->second;
}

void TokenStore::Remove(const std::string &token)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_sessions.erase(token);
}

void TokenStore::RemoveOwner(int64_t ownerId, const std::string &keepToken)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it->second.kind == WebSession::Kind::Owner && it->second.ownerId == ownerId && it->first != keepToken)
            it = m_sessions.erase(it);
        else
            ++it;
    }
}

void TokenStore::RemoveUsersOfOwner(int64_t ownerId)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it->second.kind == WebSession::Kind::User && it->second.ownerId == ownerId)
            it = m_sessions.erase(it);
        else
            ++it;
    }
}

void TokenStore::RemoveUser(int64_t userId, const std::string &keepToken)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it->second.kind == WebSession::Kind::User && it->second.userId == userId && it->first != keepToken)
            it = m_sessions.erase(it);
        else
            ++it;
    }
}

size_t TokenStore::Size() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_sessions.size();
}

void TokenStore::PruneLocked(int64_t now)
{
    if (now - m_lastPrune < 60)
        return;
    m_lastPrune = now;
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (it->second.expiresAt <= now)
            it = m_sessions.erase(it);
        else
            ++it;
    }
}

} // namespace mikrobase
