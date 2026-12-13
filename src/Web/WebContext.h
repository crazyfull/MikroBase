#ifndef MIKROBASE_WEBCONTEXT_H
#define MIKROBASE_WEBCONTEXT_H

#include <functional>

#include "LoginThrottle.h"
#include "Radius/RadiusService.h"
#include "Repositories/OwnerRepository.h"
#include "Repositories/ProfileRepository.h"
#include "Repositories/RouterRepository.h"
#include "Repositories/SessionRepository.h"
#include "Repositories/SettingsRepository.h"
#include "Repositories/UserProfileRepository.h"
#include "Repositories/UserRepository.h"
#include "SiteTable.h"
#include "SystemControl.h"
#include "TokenStore.h"

namespace mikrobase {

class CloudService;
class MetricsRepository;
class VpnRepository;

// What the controllers of both panels share.
struct WebContext
{
    OwnerRepository &owners;
    UserRepository &users;
    ProfileRepository &profiles;
    UserProfileRepository &userProfiles;
    SessionRepository &sessions;
    RouterRepository &routers;
    SettingsRepository &settings;
    RadiusService *radius;          // may be null (tests of the web part alone)

    VpnRepository *vpn = nullptr;       // what the VPN app receives; null in tests of the web part alone
    MetricsRepository *metrics = nullptr;   // the history behind the graphs of the dashboard
    CloudService *cloud = nullptr;      // backups to the cloud; null in tests of the web part alone
    SystemControl *system = nullptr;    // the process itself (database switch); null in tests of the web part alone
    SiteTable sites;                // addresses of the owners' panels
    TokenStore ownerTokens;         // sessions of the owner panel
    TokenStore userTokens;          // sessions of the end user portal
    LoginThrottle ownerLogins;
    LoginThrottle userLogins;

    WebContext(OwnerRepository &o, UserRepository &u, ProfileRepository &p, UserProfileRepository &up, SessionRepository &s,
               RouterRepository &r, SettingsRepository &st, RadiusService *rs)
        : owners(o), users(u), profiles(p), userProfiles(up), sessions(s), routers(r), settings(st), radius(rs)
    {
    }

    // Reads the addresses of all owners again (after any change of an owner). Thread safe.
    void RefreshSites(std::function<void()> done = std::function<void()>())
    {
        owners.ListSites([this, done](RepositoryResult<std::vector<OwnerSite>> &&result) {
            if (result.ok)
                sites.Rebuild(result.value);
            if (done)
                done();
        });
    }
    // Owner disabled / deleted: its routers leave RADIUS, its online users are disconnected, every sign-in ends.
    void OwnerStopped(int64_t ownerId, const std::string &cause)
    {
        routers.Reload([this, ownerId, cause](RepositoryResult<int64_t> &&) {
            RoutersChanged();
            KillOwner(ownerId, cause);
        });
        ownerTokens.RemoveOwner(ownerId);
        userTokens.RemoveUsersOfOwner(ownerId);
    }
    void RoutersChanged() { if (radius) radius->RoutersChanged(); }
    void KillOwner(int64_t ownerId, const std::string &cause) { if (radius) radius->KillOwnerAsync(ownerId, cause); }
    void ProfileRemoved(int64_t userId, int64_t userProfileId) { if (radius) radius->ProfileRemovedAsync(userId, userProfileId); }
    void KillUser(int64_t userId, const std::string &cause) { if (radius) radius->KillUserAsync(userId, cause); }
};

} // namespace mikrobase

#endif // MIKROBASE_WEBCONTEXT_H
