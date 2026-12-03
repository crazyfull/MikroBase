#include "UserRepository.h"

namespace mikrobase {

static const char *UserColumns = "id, owner_id, username, password, shared_users, enable, comment, created_at";

static User MapUser(const DatabaseResult &result, size_t row)
{
    User user;
    user.id = result.At(row, "id").AsInt64();
    user.ownerId = result.At(row, "owner_id").AsInt64();
    user.username = result.At(row, "username").AsString();
    user.password = result.At(row, "password").AsString();
    user.sharedUsers = static_cast<int>(result.At(row, "shared_users").AsInt64());
    user.enable = result.At(row, "enable").AsBool();
    user.comment = result.At(row, "comment").AsString();
    user.createdAt = result.At(row, "created_at").AsInt64();
    return user;
}

void UserRepository::Create(const User &user, RepositoryCallback<int64_t> callback)
{
    if (user.username.empty() || user.sharedUsers < 1) {
        callback(RepositoryResult<int64_t>::Failure("username is required and shared users must be at least 1"));
        return;
    }
    InsertReturningId(DatabaseStatement("INSERT INTO users(owner_id, username, password, shared_users, enable, comment, created_at) "
                                        "VALUES(?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                        {user.ownerId, user.username, user.password, user.sharedUsers, user.enable,
                                         user.comment, Now()}),
                      std::move(callback));
}

void UserRepository::Update(const User &user, RepositoryCallback<int64_t> callback)
{
    if (user.username.empty() || user.sharedUsers < 1) {
        callback(RepositoryResult<int64_t>::Failure("username is required and shared users must be at least 1"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE users SET username = ?, password = ?, shared_users = ?, enable = ?, comment = ? "
                                      "WHERE id = ? AND owner_id = ?",
                                      {user.username, user.password, user.sharedUsers, user.enable, user.comment, user.id,
                                       user.ownerId}),
                    std::move(callback));
}

void UserRepository::Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM users WHERE id = ? AND owner_id = ?", {id, ownerId}), std::move(callback));
}

void UserRepository::FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<User>> callback)
{
    QueryOne<User>(DatabaseStatement(std::string("SELECT ") + UserColumns + " FROM users WHERE id = ? AND owner_id = ?",
                                     {id, ownerId}),
                   MapUser, std::move(callback));
}

void UserRepository::FindByUsername(int64_t ownerId, const std::string &username,
                                    RepositoryCallback<std::optional<User>> callback)
{
    QueryOne<User>(DatabaseStatement(std::string("SELECT ") + UserColumns + " FROM users WHERE owner_id = ? AND username = ?",
                                     {ownerId, username}),
                   MapUser, std::move(callback));
}

void UserRepository::List(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<User>> callback)
{
    QueryRows<User>(DatabaseStatement(std::string("SELECT ") + UserColumns +
                                      " FROM users WHERE owner_id = ? ORDER BY id LIMIT ? OFFSET ?",
                                      {ownerId, limit, offset}),
                    MapUser, std::move(callback));
}

void UserRepository::Count(int64_t ownerId, RepositoryCallback<int64_t> callback)
{
    Run(DatabaseStatement("SELECT COUNT(*) AS n FROM users WHERE owner_id = ?", {ownerId}),
        [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(result.At(0, "n").AsInt64()));
        });
}

} // namespace mikrobase
