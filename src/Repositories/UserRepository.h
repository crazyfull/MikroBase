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

    void Create(const User &user, RepositoryCallback<int64_t> callback);          // value: new id
    void Update(const User &user, RepositoryCallback<int64_t> callback);          // by user.id and user.ownerId
    void Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);

    void FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<User>> callback);
    void FindByUsername(int64_t ownerId, const std::string &username, RepositoryCallback<std::optional<User>> callback);
    void List(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<User>> callback);
    void Count(int64_t ownerId, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_USERREPOSITORY_H
