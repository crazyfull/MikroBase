#ifndef MIKROBASE_METRICSREPOSITORY_H
#define MIKROBASE_METRICSREPOSITORY_H

#include <atomic>
#include <map>
#include <vector>

#include "Metrics/ClientStats.h"
#include "Metrics/SystemSampler.h"
#include "Models/Metrics.h"
#include "RepositoryBase.h"

namespace mikrobase {

// The history behind the graphs of the dashboard (tables radius_stats and server_stats).
class MetricsRepository : private RepositoryBase
{
public:
    explicit MetricsRepository(Database &database) : RepositoryBase(database) {}

    // Adds the counts of one period to the bucket that starts at `bucket` (owner id -> counts).
    void SaveRadius(int64_t bucket, const std::map<int64_t, RadiusCounts> &counts, RepositoryCallback<int64_t> callback);
    void SaveServer(const ServerSample &sample, RepositoryCallback<int64_t> callback);

    // ownerId 0 = every member. Points of `step` seconds from `from` (inclusive) to `to` (exclusive), oldest first.
    void QueryRadius(int64_t ownerId, int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<RadiusPoint>> callback);
    void QueryServer(int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<ServerPoint>> callback);

    // Deletes the older history (days <= 0: keep).
    void Prune(int radiusDays, int serverDays, RepositoryCallback<int64_t> callback);

    // The same, with the number of days the owner chose in the settings.
    void PruneFromSettings(RepositoryCallback<int64_t> callback);

    // Many periods / samples in one go (the dashboard collects them in memory and saves them every few seconds).
    using RadiusBatch = std::vector<std::pair<int64_t, std::map<int64_t, RadiusCounts>>>;     // bucket -> owner -> counts
    void SaveRadiusBatch(const RadiusBatch &batch, RepositoryCallback<int64_t> callback);
    void SaveServerBatch(const std::vector<ServerSample> &samples, RepositoryCallback<int64_t> callback);

    // The requests of the app API (see ClientStats): counted in memory, saved with FlushClients (the timer calls it).
    void RecordClient(int64_t ownerId, const ClientInfo &info);
    void FlushClients();
    void SaveClientBatch(const std::vector<ClientRow> &rows, RepositoryCallback<int64_t> callback);
    // The requests per client over the time; points of `step` seconds (a multiple of kClientStatsBucket). ownerId 0 = every member.
    void QueryClients(int64_t ownerId, int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<ClientRow>> callback);

    // How finely the history is kept (seconds); changed live from the settings.
    int RadiusInterval() const { return m_radiusInterval; }
    int ServerInterval() const { return m_serverInterval; }
    void SetRadiusInterval(int seconds) { m_radiusInterval = seconds < 1 ? 1 : seconds; }
    void SetServerInterval(int seconds) { m_serverInterval = seconds < 1 ? 1 : seconds; }

private:
    ClientStats m_clients;
    std::atomic<int> m_radiusInterval{60};
    std::atomic<int> m_serverInterval{5};
};

} // namespace mikrobase

#endif // MIKROBASE_METRICSREPOSITORY_H
