#ifndef MIKROBASE_WEBCONTEXT_H
#define MIKROBASE_WEBCONTEXT_H

#include "LoginThrottle.h"
#include "Radius/RadiusService.h"
#include "Repositories/OwnerRepository.h"
#include "Repositories/ProfileRepository.h"
#include "Repositories/RouterRepository.h"
#include "Repositories/SessionRepository.h"
#include "Repositories/SettingsRepository.h"
#include "Repositories/UserProfileRepository.h"
#include "Repositories/UserRepository.h"
#include "TokenStore.h"

namespace mikrobase {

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

    TokenStore ownerTokens;         // sessions of the owner panel
    TokenStore userTokens;          // sessions of the end user portal
    LoginThrottle ownerLogins;
    LoginThrottle userLogins;

    WebContext(OwnerRepository &o, UserRepository &u, ProfileRepository &p, UserProfileRepository &up, SessionRepository &s,
               RouterRepository &r, SettingsRepository &st, RadiusService *rs)
        : owners(o), users(u), profiles(p), userProfiles(up), sessions(s), routers(r), settings(st), radius(rs)
    {
    }

    void RoutersChanged() { if (radius) radius->RoutersChanged(); }
    void KillUser(int64_t userId, const std::string &cause) { if (radius) radius->KillUserAsync(userId, cause); }
};

} // namespace mikrobase

#endif // MIKROBASE_WEBCONTEXT_H
