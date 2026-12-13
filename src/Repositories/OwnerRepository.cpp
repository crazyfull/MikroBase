#include "OwnerRepository.h"

#include <functional>
#include <memory>

#include "Security/PasswordHasher.h"

namespace mikrobase {

static const char *OwnerColumns = "id, username, password_hash, name, enable, is_main, default_password, created_at, "
                                  "clean_days";

static Owner MapOwner(const DatabaseResult &result, size_t row)
{
    Owner owner;
    owner.id = result.At(row, "id").AsInt64();
    owner.username = result.At(row, "username").AsString();
    owner.passwordHash = result.At(row, "password_hash").AsString();
    owner.name = result.At(row, "name").AsString();
    owner.enable = result.At(row, "enable").AsBool();
    owner.isMain = result.At(row, "is_main").AsBool();
    owner.defaultPassword = result.At(row, "default_password").AsBool();
    owner.createdAt = result.At(row, "created_at").AsInt64();
    owner.cleanDays = result.At(row, "clean_days").AsInt64();
    return owner;
}

void OwnerRepository::Create(const std::string &username, const std::string &password, const std::string &name,
                             RepositoryCallback<int64_t> callback)
{
    if (username.empty() || password.empty()) {
        callback(RepositoryResult<int64_t>::Failure("username and password are required"));
        return;
    }
    const std::string hash = PasswordHasher::Hash(password);
    if (hash.empty()) {
        callback(RepositoryResult<int64_t>::Failure("cannot hash the password"));
        return;
    }
    InsertReturningId(DatabaseStatement("INSERT INTO owners(username, password_hash, name, enable, is_main, default_password, created_at) "
                                        "VALUES(?, ?, ?, 1, 0, 0, ?) RETURNING id",
                                        {username, hash, name, Now()}),
                      std::move(callback));
}

void OwnerRepository::FindById(int64_t id, RepositoryCallback<std::optional<Owner>> callback)
{
    QueryOne<Owner>(DatabaseStatement(std::string("SELECT ") + OwnerColumns + " FROM owners WHERE id = ?", {id}),
                    MapOwner, std::move(callback));
}

void OwnerRepository::FindByUsername(const std::string &username, RepositoryCallback<std::optional<Owner>> callback)
{
    QueryOne<Owner>(DatabaseStatement(std::string("SELECT ") + OwnerColumns + " FROM owners WHERE username = ?", {username}),
                    MapOwner, std::move(callback));
}

void OwnerRepository::List(RepositoryCallback<std::vector<Owner>> callback)
{
    QueryRows<Owner>(DatabaseStatement(std::string("SELECT ") + OwnerColumns + " FROM owners ORDER BY id"),
                     MapOwner, std::move(callback));
}

void OwnerRepository::Authenticate(const std::string &username, const std::string &password,
                                   RepositoryCallback<std::optional<Owner>> callback)
{
    FindByUsername(username, [password, callback](RepositoryResult<std::optional<Owner>> &&found) {
        if (!found.ok) {
            callback(std::move(found));
            return;
        }
        if (found.value && found.value->enable && PasswordHasher::Verify(password, found.value->passwordHash))
            callback(std::move(found));
        else
            callback(RepositoryResult<std::optional<Owner>>::Success(std::nullopt));
    });
}

void OwnerRepository::Update(int64_t id, const std::string &name, bool enable, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE owners SET name = ?, enable = ? WHERE id = ?", {name, enable, id}),
                    std::move(callback));
}

static const int64_t kTrafficPeriodSeconds = 30 * 86400;

void OwnerRepository::FlushTraffic(const TrafficDeltas &deltas, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    const int64_t length = kTrafficPeriodSeconds;
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    // 1. the next period, for owners whose current period is over (it starts where the old one ended, or now after a long gap)
    statements->push_back(DatabaseStatement(
        "INSERT INTO member_traffic (owner_id, period_start, period_end, download_bytes, upload_bytes) "
        "SELECT t.owner_id, CASE WHEN CAST(? AS BIGINT) < t.period_end + CAST(? AS BIGINT) THEN t.period_end ELSE CAST(? AS BIGINT) END, "
        "CASE WHEN CAST(? AS BIGINT) < t.period_end + CAST(? AS BIGINT) THEN t.period_end ELSE CAST(? AS BIGINT) END + CAST(? AS BIGINT), 0, 0 "
        "FROM member_traffic t WHERE t.period_end <= ? AND t.period_start = "
        "(SELECT MAX(x.period_start) FROM member_traffic x WHERE x.owner_id = t.owner_id)",
        {now, length, now, now, length, now, length, now}));
    // 2. the first period of owners that have none
    statements->push_back(DatabaseStatement(
        "INSERT INTO member_traffic (owner_id, period_start, period_end, download_bytes, upload_bytes) "
        "SELECT o.id, CAST(? AS BIGINT), CAST(? AS BIGINT), 0, 0 FROM owners o WHERE NOT EXISTS (SELECT 1 FROM member_traffic t WHERE t.owner_id = o.id)",
        {now, now + length}));
    // 3. the collected bytes go to the newest period
    for (const auto &entry : deltas) {
        if (entry.second.first == 0 && entry.second.second == 0)
            continue;
        statements->push_back(DatabaseStatement(
            "UPDATE member_traffic SET download_bytes = download_bytes + ?, upload_bytes = upload_bytes + ? "
            "WHERE owner_id = ? AND period_start = (SELECT MAX(x.period_start) FROM member_traffic x WHERE x.owner_id = ?)",
            {entry.second.first, entry.second.second, entry.first, entry.first}));
    }
    auto step = std::make_shared<std::function<void(size_t)>>();
    *step = [this, statements, step, callback](size_t index) {
        if (index >= statements->size()) {
            callback(RepositoryResult<int64_t>::Success(static_cast<int64_t>(statements->size())));
            *step = nullptr;                    // break the reference cycle
            return;
        }
        Run((*statements)[index], [statements, step, callback, index](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
                return;
            }
            (*step)(index + 1);
        });
    };
    (*step)(0);
}

void OwnerRepository::ListTraffic(int64_t ownerId, RepositoryCallback<std::vector<TrafficPeriod>> callback)
{
    QueryRows<TrafficPeriod>(DatabaseStatement("SELECT id, owner_id, period_start, period_end, download_bytes, upload_bytes "
                                               "FROM member_traffic WHERE owner_id = ? ORDER BY period_start DESC, id DESC LIMIT 240",
                                               {ownerId}),
                             [](const DatabaseResult &result, size_t row) {
                                 TrafficPeriod period;
                                 period.id = result.At(row, "id").AsInt64();
                                 period.ownerId = result.At(row, "owner_id").AsInt64();
                                 period.periodStart = result.At(row, "period_start").AsInt64();
                                 period.periodEnd = result.At(row, "period_end").AsInt64();
                                 period.downloadBytes = result.At(row, "download_bytes").AsInt64();
                                 period.uploadBytes = result.At(row, "upload_bytes").AsInt64();
                                 return period;
                             },
                             std::move(callback));
}

void OwnerRepository::ResetTraffic(int64_t ownerId, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    ExecuteForCount(DatabaseStatement("UPDATE member_traffic SET download_bytes = 0, upload_bytes = 0, period_start = ?, period_end = ? "
                                      "WHERE owner_id = ? AND period_start = (SELECT MAX(x.period_start) FROM member_traffic x WHERE x.owner_id = ?)",
                                      {now, now + kTrafficPeriodSeconds, ownerId, ownerId}),
                    std::move(callback));
}

void OwnerRepository::DeleteTraffic(int64_t ownerId, int64_t periodId, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM member_traffic WHERE id = ? AND owner_id = ? AND "
                                      "period_start < (SELECT MAX(x.period_start) FROM member_traffic x WHERE x.owner_id = ?)",
                                      {periodId, ownerId, ownerId}),
                    std::move(callback));
}

void OwnerRepository::SetCleanDays(int64_t id, int64_t days, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE owners SET clean_days = ? WHERE id = ?", {days, id}), std::move(callback));
}

static OwnerSite MapSite(const DatabaseResult &result, size_t row)
{
    OwnerSite site;
    site.id = result.At(row, "id").AsInt64();
    site.ownerId = result.At(row, "owner_id").AsInt64();
    site.kind = result.At(row, "kind").AsString();
    site.host = result.At(row, "host").AsString();
    site.path = result.At(row, "path").AsString();
    return site;
}

void OwnerRepository::ListSites(RepositoryCallback<std::vector<OwnerSite>> callback)
{
    QueryRows<OwnerSite>(DatabaseStatement("SELECT id, owner_id, kind, host, path FROM owner_sites ORDER BY owner_id, id"),
                         MapSite, std::move(callback));
}

void OwnerRepository::ReplaceSites(int64_t ownerId, const std::vector<OwnerSite> &sites, RepositoryCallback<int64_t> callback)
{
    std::vector<DatabaseStatement> statements;
    statements.emplace_back("DELETE FROM owner_sites WHERE owner_id = ?", std::vector<DatabaseValue>{ownerId});
    const int64_t now = Now();
    for (const OwnerSite &site : sites)
        statements.emplace_back("INSERT INTO owner_sites(owner_id, kind, host, path, created_at) VALUES(?, ?, ?, ?, ?)",
                                std::vector<DatabaseValue>{ownerId, site.kind, site.host, site.path, now});
    const size_t count = sites.size();
    if (!m_database.ExecuteTransactionAsync(std::move(statements), [callback, count](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(static_cast<int64_t>(count)));
        }))
        callback(RepositoryResult<int64_t>::Failure("database is closed or its queue is full"));
}

void OwnerRepository::ChangePassword(int64_t id, const std::string &newPassword, RepositoryCallback<int64_t> callback)
{
    const std::string hash = newPassword.empty() ? std::string() : PasswordHasher::Hash(newPassword);
    if (hash.empty()) {
        callback(RepositoryResult<int64_t>::Failure("the new password is empty or cannot be hashed"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE owners SET password_hash = ?, default_password = 0 WHERE id = ?", {hash, id}),
                    std::move(callback));
}

void OwnerRepository::Delete(int64_t id, RepositoryCallback<int64_t> callback)
{
    // The users go first: their profile assignments restrict the deletion of the profiles, so the order must be explicit.
    Run(DatabaseStatement("DELETE FROM users WHERE owner_id = ? AND owner_id IN (SELECT id FROM owners WHERE is_main = 0)", {id}),
        [this, id, callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
                return;
            }
            ExecuteForCount(DatabaseStatement("DELETE FROM owners WHERE id = ? AND is_main = 0", {id}), callback);
        });
}

} // namespace mikrobase
