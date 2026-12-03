#ifndef MIKROBASE_ACCESSPOLICY_H
#define MIKROBASE_ACCESSPOLICY_H

#include <cstdint>
#include <string>

#include "Models/Profile.h"
#include "Models/User.h"
#include "Models/UserProfile.h"

namespace mikrobase {

// What the RADIUS server decides about a user whose password was right.
struct AccessDecision
{
    bool allowed = false;
    std::string reason;              // why not (also sent to the router as Reply-Message)
    bool startProfile = false;       // the profile waits for the first authentication: start it now
    int64_t expiresAt = 0;           // 0 = never
    bool expiredByTime = false;      // the active profile ran out of time (the caller may move on to the next one)
};

// The rules, as a pure function: easy to test and the same for every owner.
class AccessPolicy
{
public:
    static AccessDecision Evaluate(const User &user, const UserProfile &userProfile, const Profile &profile, int64_t now);
};

} // namespace mikrobase

#endif // MIKROBASE_ACCESSPOLICY_H
