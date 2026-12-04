#ifndef MIKROBASE_SESSIONTERMINATOR_H
#define MIKROBASE_SESSIONTERMINATOR_H

#include <string>

#include "RadiusContext.h"

namespace mikrobase {

// Ends online sessions from MikroBase's side: the session leaves the online list at once, the router gets a
// Disconnect-Request, and the database row is closed when the router's Stop arrives (or when the wait is over).
// Reactor thread only.
class SessionTerminator
{
public:
    explicit SessionTerminator(RadiusContext &context) : m_context(context) {}

    // Returns false when the session is not online.
    bool Kill(int64_t routerId, const std::string &acctSessionId, const std::string &cause);
    void Kill(OnlineSession &session, const std::string &cause);
    // Every online session of a user (the panel disables or deletes a user, or a profile changes). Value: how many.
    size_t KillUser(int64_t userId, const std::string &cause);
    // Every online session of an owner's users (owner disabled or deleted).
    size_t KillOwner(int64_t ownerId, const std::string &cause);

    // Closes the database row of a session (reactor thread; result ignored on purpose, it is only a log of the past).
    void CloseRow(const OnlineSession &session, const std::string &cause);

private:
    RadiusContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONTERMINATOR_H
