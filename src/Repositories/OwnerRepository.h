#ifndef MIKROBASE_OWNERREPOSITORY_H
#define MIKROBASE_OWNERREPOSITORY_H

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Models/Owner.h"
#include "Models/TrafficPeriod.h"
#include "RepositoryBase.h"

namespace mikrobase {

// Owners (sellers). Creating and deleting owners is allowed to the main owner only: the web API checks that,
// this class only guarantees that the main owner itself can never be deleted.
// Password hashing (about 30 ms) runs on the calling thread.
class OwnerRepository : private RepositoryBase
{
public:
    explicit OwnerRepository(Database &database) : RepositoryBase(database) {}

    // Creates a normal (not main) owner. The callback value is its id.
    void Create(const std::string &username, const std::string &password, const std::string &name,
                RepositoryCallback<int64_t> callback);

    // ---- traffic per member (periods of 30 days; see TrafficPeriod)
    // Adds the collected bytes (owner id -> download, upload) to the current period of each owner. Also starts the
    // first period of an owner and the next one when the current period is over. Meant to be called every few minutes.
    using TrafficDeltas = std::map<int64_t, std::pair<int64_t, int64_t>>;
    void FlushTraffic(const TrafficDeltas &deltas, RepositoryCallback<int64_t> callback);
    void ListTraffic(int64_t ownerId, RepositoryCallback<std::vector<TrafficPeriod>> callback);   // newest first
    void ResetTraffic(int64_t ownerId, RepositoryCallback<int64_t> callback);                    // zero the current period, start it now
    void DeleteTraffic(int64_t ownerId, int64_t periodId, RepositoryCallback<int64_t> callback); // never the current period

    void FindById(int64_t id, RepositoryCallback<std::optional<Owner>> callback);
    void FindByUsername(const std::string &username, RepositoryCallback<std::optional<Owner>> callback);
    void List(RepositoryCallback<std::vector<Owner>> callback);

    // Panel login: the owner when the password is right and the owner is enabled, otherwise nothing.
    void Authenticate(const std::string &username, const std::string &password,
                      RepositoryCallback<std::optional<Owner>> callback);

    // Change of display name and enable flag. The callback value is the number of rows changed.
    void Update(int64_t id, const std::string &name, bool enable, RepositoryCallback<int64_t> callback);
    // The addresses of the owner's panels (already normalized and checked by SiteTable).
    void SetCleanDays(int64_t id, int64_t days, RepositoryCallback<int64_t> callback);
    // The panel / portal addresses of all owners, and the replacement of the whole list of one owner (empty = defaults).
    // The callback value of ReplaceSites is the number of addresses stored.
    void ListSites(RepositoryCallback<std::vector<OwnerSite>> callback);
    void ReplaceSites(int64_t ownerId, const std::vector<OwnerSite> &sites, RepositoryCallback<int64_t> callback);
    void ChangePassword(int64_t id, const std::string &newPassword, RepositoryCallback<int64_t> callback);

    // The main owner is never deleted (0 rows changed). Everything the owner has is deleted with it.
    void Delete(int64_t id, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_OWNERREPOSITORY_H
