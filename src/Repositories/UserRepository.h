#ifndef MIKROBASE_USERREPOSITORY_H
#define MIKROBASE_USERREPOSITORY_H

#include <optional>
#include <string>
#include <vector>

#include "Models/User.h"
#include "RepositoryBase.h"

namespace mikrobase {

// RADIUS users. Every method takes the owner id: an owner only ever reaches its own users.
class UserRepository : private RepositoryBase
{
public:
    explicit UserRepository(Database &database) : RepositoryBase(database) {}

    // Trimmed and lower case: how user names are stored and looked up.
    static std::string NormalizeUsername(const std::string &name);

    void Create(const User &user, RepositoryCallback<int64_t> callback);          // value: new id
    void Update(const User &user, RepositoryCallback<int64_t> callback);          // by user.id and user.ownerId
    void Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);

    void FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<User>> callback);
    void FindByUsername(int64_t ownerId, const std::string &username, RepositoryCallback<std::optional<User>> callback);
    void List(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<User>> callback);
    // A page of users whose name contains the text (empty text = all), by id.
    void Search(int64_t ownerId, const std::string &text, int64_t limit, int64_t offset, RepositoryCallback<std::vector<User>> callback);
    // Count for the same filter.
    void CountMatching(int64_t ownerId, const std::string &text, RepositoryCallback<int64_t> callback);
    // The end-user portal: users of every owner with this exact username (names are unique per owner only).
    void FindAllByUsername(const std::string &username, RepositoryCallback<std::vector<User>> callback);
    // The user changes its own password. Value: rows changed.
    void ChangePassword(int64_t ownerId, int64_t id, const std::string &newPassword, RepositoryCallback<int64_t> callback);
    // Adds the seconds of a finished session to the all-time uptime of the user.
    // Renewal starts the customer from zero: total download, upload and connected time.
    void ResetTotals(int64_t userId, RepositoryCallback<int64_t> callback);
    // Users whose profiles are all expired (none active / unused) and the last one ended `days` or more days ago.
    void CountExpiredUsers(int64_t ownerId, int64_t days, RepositoryCallback<int64_t> callback);
    void DeleteExpiredUsers(int64_t ownerId, int64_t days, RepositoryCallback<int64_t> callback);
    // The same for every owner that turned automatic clean-up on (owners.clean_days > 0).
    void DeleteExpiredUsersAuto(RepositoryCallback<int64_t> callback);
    void AddUptime(int64_t userId, int64_t seconds, RepositoryCallback<int64_t> callback);
    void Count(int64_t ownerId, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_USERREPOSITORY_H
