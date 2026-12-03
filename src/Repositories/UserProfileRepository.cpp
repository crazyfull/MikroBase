#include "UserProfileRepository.h"

#include "Models/Profile.h"

namespace mikrobase {

static const char *UserProfileColumns =
    "id, user_id, profile_id, status, assigned_at, started_at, expires_at, download_remaining, upload_remaining";

static UserProfile MapUserProfile(const DatabaseResult &result, size_t row)
{
    UserProfile userProfile;
    userProfile.id = result.At(row, "id").AsInt64();
    userProfile.userId = result.At(row, "user_id").AsInt64();
    userProfile.profileId = result.At(row, "profile_id").AsInt64();
    userProfile.status = ParseUserProfileStatus(result.At(row, "status").AsString());
    userProfile.assignedAt = result.At(row, "assigned_at").AsInt64();
    userProfile.startedAt = result.At(row, "started_at").AsInt64();
    userProfile.expiresAt = result.At(row, "expires_at").AsInt64();
    userProfile.downloadRemaining = result.At(row, "download_remaining").AsInt64();
    userProfile.uploadRemaining = result.At(row, "upload_remaining").AsInt64();
    return userProfile;
}

void UserProfileRepository::Assign(int64_t ownerId, int64_t userId, int64_t profileId, RepositoryCallback<int64_t> callback)
{
    // One query proves that the user and the profile belong to this owner and brings the limits.
    Run(DatabaseStatement("SELECT p.validity_seconds, p.start_with, p.download_limit, p.upload_limit "
                          "FROM profiles p JOIN users u ON u.owner_id = p.owner_id "
                          "WHERE p.id = ? AND u.id = ? AND p.owner_id = ?",
                          {profileId, userId, ownerId}),
        [this, userId, profileId, callback](DatabaseResult &&found) {
            if (!found.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(found.Error()));
                return;
            }
            if (found.RowCount() == 0) {
                callback(RepositoryResult<int64_t>::Failure("the user or the profile does not exist for this owner"));
                return;
            }

            const int64_t validity = found.At(0, "validity_seconds").AsInt64();
            const bool startNow = ParseStartWith(found.At(0, "start_with").AsString()) == StartWith::Assigned;
            const int64_t downloadLimit = found.At(0, "download_limit").AsInt64();
            const int64_t uploadLimit = found.At(0, "upload_limit").AsInt64();
            const int64_t now = Now();

            InsertReturningId(
                DatabaseStatement("INSERT INTO user_profiles(user_id, profile_id, status, assigned_at, started_at, expires_at, "
                                  "download_remaining, upload_remaining) VALUES(?, ?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                  {userId, profileId, startNow ? "active" : "waiting", now, startNow ? now : 0,
                                   (startNow && validity > 0) ? now + validity : 0,
                                   downloadLimit > 0 ? downloadLimit : UserProfile::Unlimited,
                                   uploadLimit > 0 ? uploadLimit : UserProfile::Unlimited}),
                callback);
        });
}

void UserProfileRepository::ListDetailedByUser(int64_t userId, RepositoryCallback<std::vector<UserProfileDetail>> callback)
{
    QueryRows<UserProfileDetail>(
        DatabaseStatement("SELECT up.id, up.user_id, up.profile_id, up.status, up.assigned_at, up.started_at, up.expires_at, "
                          "up.download_remaining, up.upload_remaining, p.name, p.name_for_users, p.validity_seconds, "
                          "p.download_limit, p.upload_limit, p.rate_limit "
                          "FROM user_profiles up JOIN profiles p ON p.id = up.profile_id WHERE up.user_id = ? ORDER BY up.id DESC",
                          {userId}),
        [](const DatabaseResult &result, size_t row) {
            UserProfileDetail detail;
            detail.userProfile = MapUserProfile(result, row);
            detail.profileName = result.At(row, "name").AsString();
            detail.nameForUsers = result.At(row, "name_for_users").AsString();
            detail.validitySeconds = result.At(row, "validity_seconds").AsInt64();
            detail.downloadLimit = result.At(row, "download_limit").AsInt64();
            detail.uploadLimit = result.At(row, "upload_limit").AsInt64();
            detail.rateLimit = result.At(row, "rate_limit").AsString();
            return detail;
        },
        std::move(callback));
}

void UserProfileRepository::ListByUser(int64_t userId, RepositoryCallback<std::vector<UserProfile>> callback)
{
    QueryRows<UserProfile>(DatabaseStatement(std::string("SELECT ") + UserProfileColumns +
                                             " FROM user_profiles WHERE user_id = ? ORDER BY id",
                                             {userId}),
                           MapUserProfile, std::move(callback));
}

void UserProfileRepository::FindCurrent(int64_t userId, RepositoryCallback<std::optional<UserProfile>> callback)
{
    QueryOne<UserProfile>(
        DatabaseStatement(std::string("SELECT ") + UserProfileColumns +
                              " FROM user_profiles WHERE user_id = ? AND status IN ('active', 'waiting') "
                              "ORDER BY CASE status WHEN 'active' THEN 0 ELSE 1 END, id LIMIT 1",
                          {userId}),
        MapUserProfile, std::move(callback));
}

void UserProfileRepository::Start(int64_t userProfileId, int64_t validitySeconds, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    ExecuteForCount(DatabaseStatement("UPDATE user_profiles SET status = 'active', started_at = ?, expires_at = ? "
                                      "WHERE id = ? AND status = 'waiting'",
                                      {now, validitySeconds > 0 ? now + validitySeconds : 0, userProfileId}),
                    std::move(callback));
}

void UserProfileRepository::AddUsage(int64_t userProfileId, int64_t downloadBytes, int64_t uploadBytes,
                                     RepositoryCallback<int64_t> callback)
{
    // CASE instead of MAX / GREATEST: the same SQL runs on SQLite and PostgreSQL.
    ExecuteForCount(
        DatabaseStatement("UPDATE user_profiles SET "
                          "download_remaining = CASE WHEN download_remaining < 0 THEN download_remaining "
                          "WHEN download_remaining > ? THEN download_remaining - ? ELSE 0 END, "
                          "upload_remaining = CASE WHEN upload_remaining < 0 THEN upload_remaining "
                          "WHEN upload_remaining > ? THEN upload_remaining - ? ELSE 0 END "
                          "WHERE id = ?",
                          {downloadBytes, downloadBytes, uploadBytes, uploadBytes, userProfileId}),
        std::move(callback));
}

void UserProfileRepository::SetStatus(int64_t userProfileId, UserProfileStatus status, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE user_profiles SET status = ? WHERE id = ?",
                                      {UserProfileStatusName(status), userProfileId}),
                    std::move(callback));
}

void UserProfileRepository::ExpireDue(int64_t now, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE user_profiles SET status = 'expired' "
                                      "WHERE status = 'active' AND expires_at > 0 AND expires_at <= ?",
                                      {now}),
                    std::move(callback));
}

void UserProfileRepository::Delete(int64_t userProfileId, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM user_profiles WHERE id = ?", {userProfileId}), std::move(callback));
}

} // namespace mikrobase
