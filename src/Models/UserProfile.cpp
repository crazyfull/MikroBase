#include "UserProfile.h"

namespace mikrobase {

const char *UserProfileStatusName(UserProfileStatus value)
{
    switch (value) {
    case UserProfileStatus::Waiting: return "waiting";
    case UserProfileStatus::Active:  return "active";
    default:                         return "expired";
    }
}

UserProfileStatus ParseUserProfileStatus(const std::string &text)
{
    if (text == "waiting")
        return UserProfileStatus::Waiting;
    if (text == "active")
        return UserProfileStatus::Active;
    return UserProfileStatus::Expired;
}

int64_t UserProfile::RemainingSeconds(int64_t now) const
{
    if (expiresAt == 0)
        return -1;
    return expiresAt > now ? expiresAt - now : 0;
}

} // namespace mikrobase
