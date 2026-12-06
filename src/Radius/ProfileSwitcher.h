#ifndef MIKROBASE_PROFILESWITCHER_H
#define MIKROBASE_PROFILESWITCHER_H

#include <string>

#include "RadiusContext.h"
#include "SessionTerminator.h"

namespace mikrobase {

// The profile of an online user is finished (time over or traffic used up). When the user has another profile
// waiting, that one starts and the session simply goes on with it (no disconnect); otherwise the session ends.
// Reactor thread only (the database answers come back through RadiusContext::Post).
class ProfileSwitcher
{
public:
    ProfileSwitcher(RadiusContext &context, SessionTerminator &terminator) : m_context(context), m_terminator(terminator) {}

    void Finished(OnlineSession &session, const std::string &cause);
    // The (active) profile was deleted from outside: online sessions that used it move to the next profile or end.
    void Removed(int64_t userId, int64_t removedId, const std::string &cause);

private:
    void Continue(int64_t userId, int64_t finishedId, const std::string &cause);
    RadiusContext &m_context;
    SessionTerminator &m_terminator;
};

} // namespace mikrobase

#endif // MIKROBASE_PROFILESWITCHER_H
