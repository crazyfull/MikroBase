#include "OwnerRepository.h"

#include "Security/PasswordHasher.h"

namespace mikrobase {

static const char *OwnerColumns = "id, username, password_hash, name, enable, is_main, default_password, created_at, "
                                  "panel_host, panel_path, portal_host, portal_path, clean_days";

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
    owner.panelHost = result.At(row, "panel_host").AsString();
    owner.panelPath = result.At(row, "panel_path").AsString();
    owner.portalHost = result.At(row, "portal_host").AsString();
    owner.portalPath = result.At(row, "portal_path").AsString();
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

void OwnerRepository::SetCleanDays(int64_t id, int64_t days, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE owners SET clean_days = ? WHERE id = ?", {days, id}), std::move(callback));
}

void OwnerRepository::UpdateSites(int64_t id, const std::string &panelHost, const std::string &panelPath,
                                  const std::string &portalHost, const std::string &portalPath,
                                  RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE owners SET panel_host = ?, panel_path = ?, portal_host = ?, portal_path = ? WHERE id = ?",
                                      {panelHost, panelPath, portalHost, portalPath, id}),
                    std::move(callback));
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
    ExecuteForCount(DatabaseStatement("DELETE FROM owners WHERE id = ? AND is_main = 0", {id}), std::move(callback));
}

} // namespace mikrobase
