#include "ProfileRepository.h"

namespace mikrobase {

static const char *ProfileColumns =
    "id, owner_id, name, name_for_users, validity_seconds, start_with, download_limit, upload_limit, total_limit, rate_limit";

static Profile MapProfile(const DatabaseResult &result, size_t row)
{
    Profile profile;
    profile.id = result.At(row, "id").AsInt64();
    profile.ownerId = result.At(row, "owner_id").AsInt64();
    profile.name = result.At(row, "name").AsString();
    profile.nameForUsers = result.At(row, "name_for_users").AsString();
    profile.validitySeconds = result.At(row, "validity_seconds").AsInt64();
    profile.startWith = ParseStartWith(result.At(row, "start_with").AsString());
    profile.downloadLimit = result.At(row, "download_limit").AsInt64();
    profile.uploadLimit = result.At(row, "upload_limit").AsInt64();
    profile.totalLimit = result.At(row, "total_limit").AsInt64();
    profile.rateLimit = result.At(row, "rate_limit").AsString();
    return profile;
}

static bool IsValid(const Profile &profile)
{
    return !profile.name.empty() && profile.validitySeconds >= 0 && profile.downloadLimit >= 0 && profile.uploadLimit >= 0 && profile.totalLimit >= 0;
}

void ProfileRepository::Create(const Profile &profile, RepositoryCallback<int64_t> callback)
{
    if (!IsValid(profile)) {
        callback(RepositoryResult<int64_t>::Failure("a profile needs a name and cannot have negative limits"));
        return;
    }
    InsertReturningId(DatabaseStatement("INSERT INTO profiles(owner_id, name, name_for_users, validity_seconds, start_with, "
                                        "download_limit, upload_limit, total_limit, rate_limit) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                        {profile.ownerId, profile.name, profile.nameForUsers, profile.validitySeconds,
                                         StartWithName(profile.startWith), profile.downloadLimit, profile.uploadLimit,
                                         profile.totalLimit, profile.rateLimit}),
                      std::move(callback));
}

void ProfileRepository::Update(const Profile &profile, RepositoryCallback<int64_t> callback)
{
    if (!IsValid(profile)) {
        callback(RepositoryResult<int64_t>::Failure("a profile needs a name and cannot have negative limits"));
        return;
    }
    ExecuteForCount(DatabaseStatement("UPDATE profiles SET name = ?, name_for_users = ?, validity_seconds = ?, start_with = ?, "
                                      "download_limit = ?, upload_limit = ?, total_limit = ?, rate_limit = ? WHERE id = ? AND owner_id = ?",
                                      {profile.name, profile.nameForUsers, profile.validitySeconds,
                                       StartWithName(profile.startWith), profile.downloadLimit, profile.uploadLimit,
                                       profile.totalLimit, profile.rateLimit, profile.id, profile.ownerId}),
                    std::move(callback));
}

void ProfileRepository::Delete(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM profiles WHERE id = ? AND owner_id = ?", {id, ownerId}), std::move(callback));
}

void ProfileRepository::FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<Profile>> callback)
{
    QueryOne<Profile>(DatabaseStatement(std::string("SELECT ") + ProfileColumns + " FROM profiles WHERE id = ? AND owner_id = ?",
                                        {id, ownerId}),
                      MapProfile, std::move(callback));
}

void ProfileRepository::List(int64_t ownerId, RepositoryCallback<std::vector<Profile>> callback)
{
    QueryRows<Profile>(DatabaseStatement(std::string("SELECT ") + ProfileColumns + " FROM profiles WHERE owner_id = ? ORDER BY id",
                                         {ownerId}),
                       MapProfile, std::move(callback));
}

} // namespace mikrobase
