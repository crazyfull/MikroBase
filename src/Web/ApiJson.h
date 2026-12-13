#ifndef MIKROBASE_APIJSON_H
#define MIKROBASE_APIJSON_H

#include "Json/JsonValue.h"
#include "Models/Owner.h"
#include "Models/Profile.h"
#include "Models/Router.h"
#include "Models/SessionRecord.h"
#include "Models/TrafficPeriod.h"
#include "Models/User.h"
#include "Models/UserProfileDetail.h"

namespace mikrobase {

// The shape of every object the API sends (in one place, so the panel and the end user's page agree).
class ApiJson
{
public:
    static JsonValue FromOwner(const Owner &owner);
    static JsonValue SitesOf(const std::vector<OwnerSite> &sites);   // {"sites": [{kind, host, path}]}                        // never contains the password hash
    static JsonValue FromTraffic(const TrafficPeriod &period, int64_t now);
    static JsonValue FromUser(const User &user);
    // "rateUpload" / "rateDownload" taken from a MikroTik rate limit text
    static void SetRates(JsonValue &json, const std::string &rateLimit);                           // the owner sees the password of its users
    static JsonValue FromRouter(const Router &router);
    static JsonValue FromProfile(const Profile &profile);
    static JsonValue FromSession(const SessionRecord &session);
    // remainingSeconds: -1 unlimited; a profile that has not started yet shows its whole validity
    static JsonValue FromUserProfile(const UserProfileDetail &detail, int64_t now);
};

} // namespace mikrobase

#endif // MIKROBASE_APIJSON_H
