#ifndef MIKROBASE_EXPIRYMONITOR_H
#define MIKROBASE_EXPIRYMONITOR_H

#include "Metrics/SystemSampler.h"
#include "RadiusContext.h"
#include "ProfileSwitcher.h"
#include "SessionTerminator.h"

namespace mikrobase {

// Runs on a reactor timer: disconnects the online sessions whose validity is over or whose download / upload is
// used up, marks finished profiles as expired, closes the rows of killed sessions whose Stop never came, and
// deletes old ended sessions (when the setting asks for it).
class ExpiryMonitor
{
public:
    ExpiryMonitor(RadiusContext &context, SessionTerminator &terminator, ProfileSwitcher &switcher)
        : m_context(context), m_terminator(terminator), m_switcher(switcher)
    {
    }
    ~ExpiryMonitor() { Stop(); }
    ExpiryMonitor(const ExpiryMonitor &) = delete;
    ExpiryMonitor &operator=(const ExpiryMonitor &) = delete;

    void Start();
    void Stop();
    void FlushStats();
    void FlushTraffic();            // saves the traffic collected per member (every 10 minutes, and at stop)  // saves the changed router counters
    void HistoryTick();            // every second: closes a finished RADIUS period, takes a server sample when one is due, saves in batches
    void SaveHistory(int64_t now); // closes the open period, samples once more and saves everything now (at stop)
    void Tick();        // one round; public so tests can run it without waiting

private:
    RadiusContext &m_context;
    SessionTerminator &m_terminator;
    ProfileSwitcher &m_switcher;
    int m_timer = -1;
    int m_historyTimer = -1;
    int64_t m_windowBucket = 0;                 // the RADIUS period the counts in memory belong to
    int64_t m_lastSample = 0;
    int64_t m_lastHistorySave = 0;
    MetricsRepository::RadiusBatch m_pendingRadius;
    std::vector<ServerSample> m_pendingServer;
    void FlushHistory();
    int64_t m_lastCleanup = 0;
    int64_t m_lastTrafficFlush = 0;
    int64_t m_lastUserClean = 0;
    int64_t m_lastFlush = 0;
    int64_t m_lastExpire = 0;
    int64_t m_lastPrune = 0;
    SystemSampler m_sampler;
};

} // namespace mikrobase

#endif // MIKROBASE_EXPIRYMONITOR_H
