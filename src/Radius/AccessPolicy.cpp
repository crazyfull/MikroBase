#include "AccessPolicy.h"

namespace mikrobase {

AccessDecision AccessPolicy::Evaluate(const User &user, const UserProfile &userProfile, const Profile &profile, int64_t now)
{
    AccessDecision decision;
    if (!user.enable) {
        decision.reason = "Account disabled";
        return decision;
    }

    switch (userProfile.status) {
    case UserProfileStatus::Waiting:
        decision.allowed = true;
        decision.startProfile = true;
        decision.expiresAt = profile.validitySeconds > 0 ? now + profile.validitySeconds : 0;
        return decision;
    case UserProfileStatus::Active:
        break;
    default:
        decision.reason = "Profile expired";
        return decision;
    }

    if (userProfile.expiresAt > 0 && now >= userProfile.expiresAt) {
        decision.reason = "Profile expired";
        decision.expiredByTime = true;
        return decision;
    }
    if (userProfile.downloadRemaining == 0) {
        decision.reason = "Download limit reached";
        return decision;
    }
    if (userProfile.uploadRemaining == 0) {
        decision.reason = "Upload limit reached";
        return decision;
    }
    if (userProfile.totalRemaining == 0) {
        decision.reason = "Traffic limit reached";
        return decision;
    }
    decision.allowed = true;
    decision.expiresAt = userProfile.expiresAt;
    return decision;
}

} // namespace mikrobase
