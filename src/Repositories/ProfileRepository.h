#ifndef MIKROBASE_PROFILEREPOSITORY_H
#define MIKROBASE_PROFILEREPOSITORY_H

#include <optional>
#include <vector>

#include "Models/Profile.h"
#include "RepositoryBase.h"

namespace mikrobase {

// Profiles (service plans) of the owners. Every method takes the owner id.
class ProfileRepository : private RepositoryBase
{
public:
    explicit ProfileRepository(Database &database) : RepositoryBase(database) {}

    void Create(const Profile &profile, RepositoryCallback<int64_t> callback);   // value: new id
    void Update(const Profile &profile, RepositoryCallback<int64_t> callback);   // by profile.id and profile.ownerId
    // A profile that is given to a user cannot be deleted: the callback gets an error.
    void Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback);

    void FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<Profile>> callback);
    void List(int64_t ownerId, RepositoryCallback<std::vector<Profile>> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_PROFILEREPOSITORY_H
