#ifndef MIKROBASE_METRICS_H
#define MIKROBASE_METRICS_H

#include <cstdint>
#include <string>
#include <tuple>

namespace mikrobase {

// What the routers of one member did in one period (the history of the dashboard).
struct RadiusCounts
{
    int64_t authRequests = 0, authAccepts = 0, authRejects = 0, acctRequests = 0, badRequests = 0;
    int64_t downloadBytes = 0, uploadBytes = 0;
};

// One point of the radius graphs: the sum over a step of `step` seconds starting at `t`.
struct RadiusPoint
{
    int64_t t = 0;
    RadiusCounts counts;
};

// One point of the server graphs: averages (cpu, memory) and the bytes per second (network) over a step.
struct ServerPoint
{
    int64_t t = 0;
    int cpuPermille = 0;
    int64_t memUsed = 0, memTotal = 0;
    int64_t netRxPerSecond = 0, netTxPerSecond = 0;
    int procCpuPermille = 0;
    int64_t procRss = 0;
    int64_t procRxPerSecond = 0, procTxPerSecond = 0;
};

// Who sends the requests of the app API: what the app tells about itself in the body of a request (all optional).
struct ClientInfo
{
    std::string platform;       // "android", "ios", ...
    std::string osVersion;      // "Android 14 (API 34)"
    std::string appVersion;     // "0.1.0"
    std::string coreVersion;    // the version of ArsPandCore inside the app

    bool operator<(const ClientInfo &o) const
    {
        return std::tie(platform, osVersion, appVersion, coreVersion) < std::tie(o.platform, o.osVersion, o.appVersion, o.coreVersion);
    }
};

// The number of requests one kind of client sent in one period.
struct ClientRow
{
    int64_t bucket = 0;         // start of the period (seconds)
    int64_t ownerId = 0;
    ClientInfo info;
    int64_t requests = 0;
};

constexpr int64_t kClientStatsBucket = 300;     // seconds per saved period of the app request history

} // namespace mikrobase

#endif // MIKROBASE_METRICS_H
