#ifndef MIKROBASE_USERPROFILEREPOSITORY_H
#define MIKROBASE_USERPROFILEREPOSITORY_H

#include <optional>
#include <vector>

#include "Models/UserProfile.h"
#include "Models/UserProfileDetail.h"
#include "RepositoryBase.h"

namespace mikrobase {

// Profiles given to users and what is left of them (remaining download, upload and validity).
class UserProfileRepository : private RepositoryBase
{
public:
    explicit UserProfileRepository(Database &database) : RepositoryBase(database) {}

    // Gives a profile to a user of the same owner. The limits of the profile become the remaining amounts;
    // a profile that starts with "assigned" is active at once, one that starts with "first-auth" waits.
    // Fails when the user or the profile does not belong to the owner. Value: id of the new user profile.
    void Assign(int64_t ownerId, int64_t userId, int64_t profileId, RepositoryCallback<int64_t> callback);

    void ListByUser(int64_t userId, RepositoryCallback<std::vector<UserProfile>> callback);

    // Same with the name and the limits of the profile, newest first.
    void ListDetailedByUser(int64_t userId, RepositoryCallback<std::vector<UserProfileDetail>> callback);

    // The profile that serves the user now: the active one, else the oldest waiting one.
    void FindCurrent(int64_t userId, RepositoryCallback<std::optional<UserProfile>> callback);

    // waiting -> active at the first authentication; the expiry is now + validitySeconds (0 = never).
    // Value: 1 when it was started, 0 when it was not waiting.
    void Start(int64_t userProfileId, int64_t validitySeconds, RepositoryCallback<int64_t> callback);

    // Subtracts the bytes from the remaining amounts (an unlimited amount stays unlimited, none goes below 0).
    void AddUsage(int64_t userProfileId, int64_t downloadBytes, int64_t uploadBytes, RepositoryCallback<int64_t> callback);

    void SetStatus(int64_t userProfileId, UserProfileStatus status, RepositoryCallback<int64_t> callback);

    // active profiles whose validity is over become expired. Value: how many.
    void ExpireDue(int64_t now, RepositoryCallback<int64_t> callback);

    void Delete(int64_t userProfileId, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_USERPROFILEREPOSITORY_H
