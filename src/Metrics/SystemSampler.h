#ifndef MIKROBASE_SYSTEMSAMPLER_H
#define MIKROBASE_SYSTEMSAMPLER_H

#include <cstdint>

namespace mikrobase {

// One look at the server and at the MikroBase process (the values since the previous look).
struct ServerSample
{
    int64_t at = 0;
    int seconds = 0;                // length of the period the values describe
    int cpuPermille = 0;            // whole server, 0..1000
    int64_t memUsed = 0;            // whole server, bytes (without cache)
    int64_t memTotal = 0;
    int64_t netRx = 0;              // bytes received / sent in the period, all network interfaces except lo
    int64_t netTx = 0;
    int procCpuPermille = 0;        // of one core: 1000 = one full core (can be more with many threads)
    int64_t procRss = 0;            // resident memory of the process, bytes
    int64_t procRx = 0;             // bytes of the sockets of this process (netRector counts them)
    int64_t procTx = 0;
};

// Reads /proc (Linux). The first Sample() only remembers the counters and returns false.
class SystemSampler
{
public:
    bool Sample(ServerSample &sample);

private:
    bool m_primed = false;
    int64_t m_at = 0;
    uint64_t m_cpuTotal = 0, m_cpuIdle = 0, m_procTicks = 0, m_netRx = 0, m_netTx = 0, m_procRx = 0, m_procTx = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_SYSTEMSAMPLER_H
