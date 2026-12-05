#ifndef MIKROBASE_USERPROFILE_H
#define MIKROBASE_USERPROFILE_H

#include <cstdint>
#include <string>

namespace mikrobase {

enum class UserProfileStatus {
    Waiting,     // assigned, validity not started yet (profile starts with the first authentication)
    Active,      // validity is running
    Expired      // validity over or a limit used up
};

const char *UserProfileStatusName(UserProfileStatus value);               // "waiting" / "active" / "expired"
UserProfileStatus ParseUserProfileStatus(const std::string &text);        // unknown text -> Expired

// A profile given to a user, with what is left of it. The remaining download / upload / time are
// stored here and read from here (the RADIUS server updates them while the user is online).
struct UserProfile
{
    static constexpr int64_t Unlimited = -1;

    int64_t id = 0;
    int64_t userId = 0;
    int64_t profileId = 0;
    UserProfileStatus status = UserProfileStatus::Waiting;
    int64_t assignedAt = 0;          // unix seconds
    int64_t startedAt = 0;           // 0 = not started
    int64_t expiresAt = 0;           // 0 = never (or not started yet)
    int64_t endedAt = 0;             // when it expired (0 = not expired)
    int64_t downloadRemaining = Unlimited;   // bytes, Unlimited (-1) = no limit
    int64_t uploadRemaining = Unlimited;     // bytes, Unlimited (-1) = no limit
    int64_t totalRemaining = Unlimited;      // download + upload together, Unlimited (-1) = no limit

    // Seconds left at "now": -1 when there is no expiry, 0 when it is over.
    int64_t RemainingSeconds(int64_t now) const;
};

} // namespace mikrobase

#endif // MIKROBASE_USERPROFILE_H
