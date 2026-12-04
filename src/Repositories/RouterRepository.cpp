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
