#ifndef MIKROBASE_TRAFFICPERIOD_H
#define MIKROBASE_TRAFFICPERIOD_H

#include <cstdint>

namespace mikrobase {

// The traffic of all users of one member during one period (30 days). Rows are only added to: they survive the
// deletion of users, and only the main owner can reset or delete them.
struct TrafficPeriod
{
    int64_t id = 0;
    int64_t ownerId = 0;
    int64_t periodStart = 0;
    int64_t periodEnd = 0;
    int64_t downloadBytes = 0;
    int64_t uploadBytes = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_TRAFFICPERIOD_H
