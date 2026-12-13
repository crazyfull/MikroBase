#ifndef MIKROBASE_VPNREPOSITORY_H
#define MIKROBASE_VPNREPOSITORY_H

#include <memory>
#include <optional>
#include <vector>

#include "Models/Vpn.h"
#include "RepositoryBase.h"

namespace mikrobase {

// What the VPN app receives (tables vpn_settings, vpn_configs, vpn_notices, vpn_notice_views). Every method takes the owner id.
class VpnRepository : private RepositoryBase
{
public:
    explicit VpnRepository(Database &database) : RepositoryBase(database) {}

    // ---- settings: an owner that never saved any has the defaults
    void GetSettings(int64_t ownerId, RepositoryCallback<VpnSettings> callback);
    void SaveSettings(const VpnSettings &settings, RepositoryCallback<int64_t> callback);

    // ---- configs (the server entries)
    void CreateConfig(const VpnConfig &config, RepositoryCallback<int64_t> callback);          // value: new id; it goes to the end of the list
    void UpdateConfig(const VpnConfig &config, RepositoryCallback<int64_t> callback);          // by id and ownerId; keeps sortOrder
    void DeleteConfig(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);
    void FindConfig(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<VpnConfig>> callback);
    void ListConfigs(int64_t ownerId, bool onlyEnabled, RepositoryCallback<std::vector<VpnConfig>> callback);
    // The configs get the sort order of their place in `ids` (ids of other owners are ignored; the rest keeps its relative order behind).
    void SetConfigOrder(int64_t ownerId, const std::vector<int64_t> &ids, RepositoryCallback<int64_t> callback);

    // ---- notices
    void CreateNotice(const VpnNotice &notice, RepositoryCallback<int64_t> callback);
    // resetViews: everybody sees the notice again from the start (the text or the number of views changed)
    void UpdateNotice(const VpnNotice &notice, bool resetViews, RepositoryCallback<int64_t> callback);
    void DeleteNotice(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);
    void FindNotice(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<VpnNotice>> callback);
    void ListNotices(int64_t ownerId, RepositoryCallback<std::vector<VpnNotice>> callback);
    // The notices ONE user still has to see now: switched on, inside its time window, and seen fewer times than maxViews (0 = always).
    void ListNoticesFor(int64_t ownerId, int64_t userId, int64_t now, RepositoryCallback<std::vector<VpnNotice>> callback);
    // The user saw these notices once more (ids of other owners are ignored). Value: how many were counted.
    void MarkNoticesSeen(int64_t ownerId, int64_t userId, const std::vector<int64_t> &ids, RepositoryCallback<int64_t> callback);
    // How many users have seen each notice at least once (id -> users).
    void CountNoticeViewers(int64_t ownerId, RepositoryCallback<std::vector<std::pair<int64_t, int64_t>>> callback);

private:
    void RunSequence(std::shared_ptr<std::vector<DatabaseStatement>> statements, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_VPNREPOSITORY_H
