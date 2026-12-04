#ifndef MIKROBASE_ROUTERSTATS_H
#define MIKROBASE_ROUTERSTATS_H

#include <cstdint>

namespace mikrobase {

// What one router has asked of the RADIUS server since the last reset (like the counters of the MikroTik User Manager).
struct RouterStats
{
    int64_t routerId = 0;
    int64_t authRequests = 0;       // Access-Request received
    int64_t authAccepts = 0;        // ... answered with Access-Accept
    int64_t authRejects = 0;        // ... answered with Access-Reject
    int64_t acctRequests = 0;       // Accounting-Request received
    int64_t badRequests = 0;        // requests that could not be used (no user name, no session id, unknown type)
    int64_t resetAt = 0;            // unix seconds of the last reset, 0 = never
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTERSTATS_H
