#ifndef MIKROBASE_METRICSREPOSITORY_H
#define MIKROBASE_METRICSREPOSITORY_H

#include <map>
#include <vector>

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

    static constexpr int64_t kBucketSeconds = 300;
};

} // namespace mikrobase

#endif // MIKROBASE_METRICSREPOSITORY_H
