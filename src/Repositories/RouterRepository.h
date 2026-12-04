#ifndef MIKROBASE_ROUTERREPOSITORY_H
#define MIKROBASE_ROUTERREPOSITORY_H

#include <optional>
#include <vector>

#include "Models/Router.h"
#include "Models/RouterStats.h"
#include "RepositoryBase.h"
#include "RouterCache.h"

namespace mikrobase {

// Routers of the owners. The repository keeps a RouterCache: Reload() fills it at startup and every
// successful Create / Update / Delete refreshes it before the callback runs, so the RADIUS server
// never queries this table for a packet.
class RouterRepository : private RepositoryBase
{
public:
    explicit RouterRepository(Database &database) : RepositoryBase(database) {}

    const RouterCache &Cache() const { return m_cache; }

    // The saved counters of all routers / save the counters of one router (insert or update).
    void LoadStats(RepositoryCallback<std::vector<RouterStats>> callback);
    void SaveStats(const RouterStats &stats, RepositoryCallback<int64_t> callback);

    // Loads the routers of the enabled owners from the database into the cache. The callback value is the number of enabled routers.
    void Reload(RepositoryCallback<int64_t> callback);

    void Create(const Router &router, RepositoryCallback<int64_t> callback);
    void Update(const Router &router, RepositoryCallback<int64_t> callback);   // by router.id and router.ownerId
    void Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);

    void FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<Router>> callback);
    void ListByOwner(int64_t ownerId, RepositoryCallback<std::vector<Router>> callback);

private:
    // Runs the callback after the cache was refreshed (or with the original failure).
    RepositoryCallback<int64_t> ThenReload(RepositoryCallback<int64_t> callback);

    RouterCache m_cache;
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTERREPOSITORY_H
