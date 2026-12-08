#ifndef MIKROBASE_RADIUSCONTEXT_H
#define MIKROBASE_RADIUSCONTEXT_H

#include <functional>
#include <memory>
#include <utility>

#include "DisconnectService.h"
#include "RadiusSettings.h"
#include "Repositories/MetricsRepository.h"
#include "Repositories/OwnerRepository.h"
#include "Repositories/ProfileRepository.h"
#include "Repositories/RouterRepository.h"
#include "Repositories/SessionRepository.h"
#include "Repositories/UserProfileRepository.h"
#include "Repositories/UserRepository.h"
#include "RouterStatsRegistry.h"
#include "SessionTable.h"
#include "clsEpollReactor.h"

namespace mikrobase {

// What the RADIUS handlers share. The table and the disconnect service belong to the reactor thread; database
// callbacks run on other threads and come back with Post().
struct RadiusContext
{
    RadiusContext(netrector::EpollReactor *reactorPointer, UserRepository &userRepository, ProfileRepository &profileRepository,
                  UserProfileRepository &userProfileRepository, SessionRepository &sessionRepository,
                  RouterRepository &routerRepository, const RadiusSettings &radiusSettings)
        : reactor(reactorPointer), users(userRepository), profiles(profileRepository), userProfiles(userProfileRepository),
          sessions(sessionRepository), routers(routerRepository), settings(radiusSettings), disconnect(reactorPointer)
    {
    }

    netrector::EpollReactor *reactor;
    UserRepository &users;
    ProfileRepository &profiles;
    UserProfileRepository &userProfiles;
    SessionRepository &sessions;
    RouterRepository &routers;
    RadiusSettings settings;
    SessionTable table;
    RouterStatsRegistry routerStats;
    DisconnectService disconnect;
    MetricsRepository *metrics = nullptr;                           // set by the application: the history of the dashboard is saved there
    OwnerRepository *owners = nullptr;                              // set by the application: traffic per member is saved there
    OwnerRepository::TrafficDeltas pendingTraffic;                  // owner id -> (download, upload) not saved yet; reactor thread only

    // record = false when the bytes are put back after a failed save (the history has them already)
    void AddTraffic(int64_t ownerId, int64_t download, int64_t upload, bool record = true)
    {
        if (download <= 0 && upload <= 0)
            return;
        if (record)
            routerStats.AddBytes(ownerId, download, upload);
        auto &entry = pendingTraffic[ownerId];
        entry.first += download > 0 ? download : 0;
        entry.second += upload > 0 ? upload : 0;
    }
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    // Runs the function on the reactor thread, unless the service was stopped meanwhile. Thread safe.
    void Post(std::function<void()> function)
    {
        std::shared_ptr<bool> token = alive;
        reactor->post([token, function = std::move(function)] {
            if (*token)
                function();
        });
    }
};

} // namespace mikrobase

#endif // MIKROBASE_RADIUSCONTEXT_H
