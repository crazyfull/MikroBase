#include "RouterRepository.h"

namespace mikrobase {

static const char *RouterColumns = "id, owner_id, name, address, secret, coa_port, coa_secret, enable";

static Router MapRouter(const DatabaseResult &result, size_t row)
{
    Router router;
    router.id = result.At(row, "id").AsInt64();
    router.ownerId = result.At(row, "owner_id").AsInt64();
    router.name = result.At(row, "name").AsString();
    router.address = result.At(row, "address").AsString();
    router.secret = result.At(row, "secret").AsString();
    router.coaPort = static_cast<int>(result.At(row, "coa_port").AsInt64());
    router.coaSecret = result.At(row, "coa_secret").AsString();
    router.enable = result.At(row, "enable").AsBool();
    return router;
}

void RouterRepository::LoadStats(RepositoryCallback<std::vector<RouterStats>> callback)
{
    QueryRows<RouterStats>(
        DatabaseStatement("SELECT router_id, auth_requests, auth_accepts, auth_rejects, acct_requests, bad_requests, reset_at "
                          "FROM router_stats"),
        [](const DatabaseResult &result, size_t row) {
            RouterStats stats;
            stats.routerId = result.At(row, "router_id").AsInt64();
            stats.authRequests = result.At(row, "auth_requests").AsInt64();
            stats.authAccepts = result.At(row, "auth_accepts").AsInt64();
            stats.authRejects = result.At(row, "auth_rejects").AsInt64();
            stats.acctRequests = result.At(row, "acct_requests").AsInt64();
            stats.badRequests = result.At(row, "bad_requests").AsInt64();
            stats.resetAt = result.At(row, "reset_at").AsInt64();
            return stats;
        },
        std::move(callback));
}

void RouterRepository::SaveStats(const RouterStats &stats, RepositoryCallback<int64_t> callback)
{
    // a router deleted meanwhile makes the foreign key fail: the counters are of no use then
    ExecuteForCount(
        DatabaseStatement("INSERT INTO router_stats(router_id, auth_requests, auth_accepts, auth_rejects, acct_requests, "
                          "bad_requests, reset_at) VALUES(?, ?, ?, ?, ?, ?, ?) ON CONFLICT(router_id) DO UPDATE SET "
                          "auth_requests = excluded.auth_requests, auth_accepts = excluded.auth_accepts, "
                          "auth_rejects = excluded.auth_rejects, acct_requests = excluded.acct_requests, "
                          "bad_requests = excluded.bad_requests, reset_at = excluded.reset_at",
                          {stats.routerId, stats.authRequests, stats.authAccepts, stats.authRejects, stats.acctRequests,
                           stats.badRequests, stats.resetAt}),
        std::move(callback));
}

void RouterRepository::Reload(RepositoryCallback<int64_t> callback)
{
    // routers of a disabled owner are not loaded: RADIUS does not know them, so none of that owner's users can log in
    QueryRows<Router>(DatabaseStatement("SELECT r.id, r.owner_id, r.name, r.address, r.secret, r.coa_port, r.coa_secret, r.enable "
                                        "FROM routers r JOIN owners o ON o.id = r.owner_id WHERE o.enable = 1"),
                      MapRouter,
                      [this, callback](RepositoryResult<std::vector<Router>> &&routers) {
                          if (!routers.ok) {
                              callback(RepositoryResult<int64_t>::Failure(routers.error));
                              return;
                          }
                          m_cache.Replace(routers.value);
                          callback(RepositoryResult<int64_t>::Success(static_cast<int64_t>(m_cache.Size())));
                      });
}

RepositoryCallback<int64_t> RouterRepository::ThenReload(RepositoryCallback<int64_t> callback)
{
    return [this, callback](RepositoryResult<int64_t> &&written) {
        if (!written.ok) {
            callback(std::move(written));
            return;
        }
        const int64_t value = written.value;
        Reload([callback, value](RepositoryResult<int64_t> &&reloaded) {
            if (!reloaded.ok)
                callback(std::move(reloaded));
            else
                callback(RepositoryResult<int64_t>::Success(value));
        });
    };
}

void RouterRepository::Create(const Router &router, RepositoryCallback<int64_t> callback)
{
    if (router.address.empty() || router.secret.empty()) {
        callback(RepositoryResult<int64_t>::Failure("address and secret are required"));
        return;
    }
    InsertReturningId(DatabaseStatement("INSERT INTO routers(owner_id, name, address, secret, coa_port, coa_secret, enable) "
                                        "VALUES(?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                        {router.ownerId, router.name, router.address, router.secret, router.coaPort,
                                         router.coaSecret, router.enable}),
                      ThenReload(std::move(callback)));
}

void RouterRepository::Update(const Router &router, RepositoryCallback<int64_t> callback)
{
    if (router.address.empty() || router.secret.empty()) {
        callback(RepositoryResult<int64_t>::Failure("address and secret are required"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE routers SET name = ?, address = ?, secret = ?, coa_port = ?, coa_secret = ?, enable = ? "
                                      "WHERE id = ? AND owner_id = ?",
                                      {router.name, router.address, router.secret, router.coaPort, router.coaSecret,
                                       router.enable, router.id, router.ownerId}),
                    ThenReload(std::move(callback)));
}

void RouterRepository::Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM routers WHERE id = ? AND owner_id = ?", {id, ownerId}),
                    ThenReload(std::move(callback)));
}

void RouterRepository::FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<Router>> callback)
{
    QueryOne<Router>(DatabaseStatement(std::string("SELECT ") + RouterColumns + " FROM routers WHERE id = ? AND owner_id = ?",
                                       {id, ownerId}),
                     MapRouter, std::move(callback));
}

void RouterRepository::ListByOwner(int64_t ownerId, RepositoryCallback<std::vector<Router>> callback)
{
    QueryRows<Router>(DatabaseStatement(std::string("SELECT ") + RouterColumns + " FROM routers WHERE owner_id = ? ORDER BY id",
                                        {ownerId}),
                      MapRouter, std::move(callback));
}

} // namespace mikrobase
