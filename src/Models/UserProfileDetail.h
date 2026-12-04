#ifndef MIKROBASE_USERPROFILEDETAIL_H
#define MIKROBASE_USERPROFILEDETAIL_H

#include <cstdint>
#include <string>

#include "UserProfile.h"

namespace mikrobase {

// A profile of a user together with what the profile itself says (for the panel and for the end user's page).
struct UserProfileDetail
{
    UserProfile userProfile;
    std::string profileName;
    std::string nameForUsers;
    int64_t validitySeconds = 0;
    int64_t downloadLimit = 0;       // bytes in the whole profile, 0 = unlimited
    int64_t uploadLimit = 0;
    int64_t totalLimit = 0;
    std::string rateLimit;
};

} // namespace mikrobase

#endif // MIKROBASE_USERPROFILEDETAIL_H
