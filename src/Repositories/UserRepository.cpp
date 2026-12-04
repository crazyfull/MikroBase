#include "UserRepository.h"

#include <cctype>

namespace mikrobase {

static const char *UserColumns = "id, owner_id, username, password, shared_users, enable, description, phone, email, telegram, "
                                 "total_download, total_upload, total_uptime, created_at";

// User names are compared in lower case without surrounding blanks everywhere (panel, portal, RADIUS).
std::string UserRepository::NormalizeUsername(const std::string &name)
{
    size_t begin = 0, end = name.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(name[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(name[end - 1])))
        --end;
    std::string text = name.substr(begin, end - begin);
    for (char &c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

static User MapUser(const DatabaseResult &result, size_t row)
{
    User user;
    user.id = result.At(row, "id").AsInt64();
    user.ownerId = result.At(row, "owner_id").AsInt64();
    user.username = result.At(row, "username").AsString();
    user.password = result.At(row, "password").AsString();
    user.sharedUsers = static_cast<int>(result.At(row, "shared_users").AsInt64());
    user.enable = result.At(row, "enable").AsBool();
    user.description = result.At(row, "description").AsString();
    user.phone = result.At(row, "phone").AsString();
    user.email = result.At(row, "email").AsString();
    user.telegram = result.At(row, "telegram").AsString();
    user.totalDownload = result.At(row, "total_download").AsInt64();
    user.totalUpload = result.At(row, "total_upload").AsInt64();
    user.totalUptime = result.At(row, "total_uptime").AsInt64();
    user.createdAt = result.At(row, "created_at").AsInt64();
    return user;
}

void UserRepository::Create(const User &input, RepositoryCallback<int64_t> callback)
{
    User user = input;
    user.username = NormalizeUsername(user.username);
    if (user.username.empty() || user.sharedUsers < 1) {
        callback(RepositoryResult<int64_t>::Failure("username is required and shared users must be at least 1"));
        return;
    }
    InsertReturningId(DatabaseStatement("INSERT INTO users(owner_id, username, password, shared_users, enable, description, phone, email, telegram, created_at) "
                                        "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                        {user.ownerId, user.username, user.password, user.sharedUsers, user.enable,
                                         user.description, user.phone, user.email, user.telegram, Now()}),
                      std::move(callback));
}

void UserRepository::Update(const User &input, RepositoryCallback<int64_t> callback)
{
    User user = input;
    user.username = NormalizeUsername(user.username);
    if (user.username.empty() || user.sharedUsers < 1) {
        callback(RepositoryResult<int64_t>::Failure("username is required and shared users must be at least 1"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE users SET username = ?, password = ?, shared_users = ?, enable = ?, description = ?, "
                                      "phone = ?, email = ?, telegram = ? WHERE id = ? AND owner_id = ?",
                                      {user.username, user.password, user.sharedUsers, user.enable, user.description,
                                       user.phone, user.email, user.telegram, user.id, user.ownerId}),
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
                                     {ownerId, NormalizeUsername(username)}),
                   MapUser, std::move(callback));
}

void UserRepository::List(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<User>> callback)
{
    QueryRows<User>(DatabaseStatement(std::string("SELECT ") + UserColumns +
                                      " FROM users WHERE owner_id = ? ORDER BY id LIMIT ? OFFSET ?",
                                      {ownerId, limit, offset}),
                    MapUser, std::move(callback));
}

// Turns the text into a LIKE pattern that matches it literally anywhere (\\ is the escape character).
static std::string LikePattern(const std::string &text)
{
    std::string pattern = "%";
    for (char c : text) {
        if (c == '%' || c == '_' || c == '\\')
            pattern.push_back('\\');
        pattern.push_back(c);
    }
    pattern.push_back('%');
    return pattern;
}

void UserRepository::Search(int64_t ownerId, const std::string &text, int64_t limit, int64_t offset,
                            RepositoryCallback<std::vector<User>> callback)
{
    if (text.empty()) {
        List(ownerId, limit, offset, std::move(callback));
        return;
    }
    QueryRows<User>(DatabaseStatement(std::string("SELECT ") + UserColumns +
                                      " FROM users WHERE owner_id = ? AND LOWER(username) LIKE LOWER(?) ESCAPE '\\' "
                                      "ORDER BY id LIMIT ? OFFSET ?",
                                      {ownerId, LikePattern(text), limit, offset}),
                    MapUser, std::move(callback));
}

void UserRepository::CountMatching(int64_t ownerId, const std::string &text, RepositoryCallback<int64_t> callback)
{
    if (text.empty()) {
        Count(ownerId, std::move(callback));
        return;
    }
    Run(DatabaseStatement("SELECT COUNT(*) AS n FROM users WHERE owner_id = ? AND LOWER(username) LIKE LOWER(?) ESCAPE '\\'",
                          {ownerId, LikePattern(text)}),
        [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(result.At(0, "n").AsInt64()));
        });
}

void UserRepository::FindAllByUsername(const std::string &username, RepositoryCallback<std::vector<User>> callback)
{
    QueryRows<User>(DatabaseStatement(std::string("SELECT ") + UserColumns + " FROM users WHERE username = ? ORDER BY id",
                                      {NormalizeUsername(username)}),
                    MapUser, std::move(callback));
}

void UserRepository::ChangePassword(int64_t ownerId, int64_t id, const std::string &newPassword,
                                    RepositoryCallback<int64_t> callback)
{
    if (newPassword.empty()) {
        callback(RepositoryResult<int64_t>::Failure("the new password is empty"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE users SET password = ? WHERE id = ? AND owner_id = ?", {newPassword, id, ownerId}),
                    std::move(callback));
}

void UserRepository::AddUptime(int64_t userId, int64_t seconds, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE users SET total_uptime = total_uptime + ? WHERE id = ?", {seconds, userId}),
                    std::move(callback));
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
