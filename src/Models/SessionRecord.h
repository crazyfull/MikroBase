#ifndef MIKROBASE_SESSIONRECORD_H
#define MIKROBASE_SESSIONRECORD_H

#include <cstdint>
#include <string>

namespace mikrobase {

// One accounting session as stored in the sessions table. MikroBase only writes here; while a session is
// online the RADIUS server keeps it in memory, so the hot path never reads this table.
struct SessionRecord
{
    int64_t id = 0;
    int64_t ownerId = 0;
    int64_t userId = 0;
    int64_t routerId = 0;
    std::string username;
    std::string acctSessionId;       // Acct-Session-Id of the router
    std::string framedIp;
    std::string callingStationId;    // usually the MAC address
    int64_t startedAt = 0;
    int64_t lastUpdate = 0;
    int64_t endedAt = 0;             // 0 while the session is online
    int64_t downloadBytes = 0;
    int64_t uploadBytes = 0;
    std::string terminateCause;
    bool active = true;
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONRECORD_H
