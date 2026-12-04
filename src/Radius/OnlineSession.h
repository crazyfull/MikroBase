#ifndef MIKROBASE_ONLINESESSION_H
#define MIKROBASE_ONLINESESSION_H

#include <cstdint>
#include <memory>
#include <string>

#include "Models/Router.h"
#include "Models/UserProfile.h"

namespace mikrobase {

// One session that is online now, kept in memory by SessionTable (reactor thread only).
// Byte counters follow the user: download = Acct-Output-Octets of the router, upload = Acct-Input-Octets.
struct OnlineSession
{
    int64_t dbId = 0;                       // row of the sessions table (0 until the insert is answered)
    int64_t ownerId = 0;
    int64_t userId = 0;
    int64_t userProfileId = 0;              // 0 = the user has no profile (usage is not charged)
    std::shared_ptr<const Router> router;
    std::string username;
    std::string acctSessionId;
    std::string nasIp;                      // address the last packet came from (target of Disconnect-Request)
    std::string framedIp;
    std::string callingStationId;
    int64_t startedAt = 0;
    int64_t lastUpdate = 0;
    uint64_t sequence = 0;                  // order of arrival, breaks ties of startedAt

    int64_t downloadTotal = 0;              // totals reported by the router
    int64_t uploadTotal = 0;
    int64_t remainingDownload = UserProfile::Unlimited;   // what is left, kept up to date in memory
    int64_t remainingUpload = UserProfile::Unlimited;
    int64_t remainingTotal = UserProfile::Unlimited;      // download + upload together
    bool switching = false;                 // a move to the next profile is being made (do not start another)
    int64_t expiresAt = 0;                  // 0 = never

    // Takes new totals from the router. The bytes since the last call go to deltaDownload / deltaUpload
    // (a counter that went backwards means the router restarted the count: the new total is the delta)
    // and are subtracted from the remaining amounts.
    void ApplyTotals(int64_t download, int64_t upload, int64_t &deltaDownload, int64_t &deltaUpload);

    // true when the session has to end now; cause says why ("Session-Timeout", "Download-Limit", "Upload-Limit")
    bool MustEnd(int64_t now, std::string &cause) const;

    std::string Key() const;
};

} // namespace mikrobase

#endif // MIKROBASE_ONLINESESSION_H
