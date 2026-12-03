#ifndef MIKROBASE_ROUTERCACHE_H
#define MIKROBASE_ROUTERCACHE_H

#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "Models/Router.h"

namespace mikrobase {

// The enabled routers in memory, so a RADIUS packet finds its router (and owner and secret) without a query.
// RouterRepository replaces the content whenever the routers table changes.
// Many threads may Find() at once; Replace() is rare.
class RouterCache
{
public:
    // Replaces everything with the enabled routers of the list.
    void Replace(const std::vector<Router> &routers);

    // The router of this source IP, else the router with address 0.0.0.0, else nullptr.
    std::shared_ptr<const Router> Find(const std::string &sourceIp) const;

    // The router with this id (any address, also 0.0.0.0), or nullptr.
    std::shared_ptr<const Router> FindById(int64_t id) const;
    // Every enabled router.
    std::vector<std::shared_ptr<const Router>> All() const;
    size_t Size() const;

private:
    mutable std::shared_mutex m_mutex;
    std::unordered_map<std::string, std::shared_ptr<const Router>> m_byAddress;
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTERCACHE_H
