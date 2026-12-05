#include "UserProfileRepository.h"

#include "Models/Profile.h"

namespace mikrobase {

static const char *UserProfileColumns =
    "id, user_id, profile_id, status, assigned_at, started_at, expires_at, ended_at, download_remaining, upload_remaining, total_remaining";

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
    userProfile.endedAt = result.At(row, "ended_at").AsInt64();
    userProfile.downloadRemaining = result.At(row, "download_remaining").AsInt64();
    userProfile.uploadRemaining = result.At(row, "upload_remaining").AsInt64();
    userProfile.totalRemaining = result.At(row, "total_remaining").AsInt64();
    return userProfile;
}

void UserProfileRepository::Assign(int64_t ownerId, int64_t userId, int64_t profileId, RepositoryCallback<int64_t> callback)
{
    // One query proves that the user and the profile belong to this owner and brings the limits.
    Run(DatabaseStatement("SELECT p.validity_seconds, p.start_with, p.download_limit, p.upload_limit, p.total_limit "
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
            const int64_t totalLimit = found.At(0, "total_limit").AsInt64();
            const int64_t now = Now();

            InsertReturningId(
                DatabaseStatement("INSERT INTO user_profiles(user_id, profile_id, status, assigned_at, started_at, expires_at, "
                                  "download_remaining, upload_remaining, total_remaining) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                  {userId, profileId, startNow ? "active" : "waiting", now, startNow ? now : 0,
                                   (startNow && validity > 0) ? now + validity : 0,
                                   downloadLimit > 0 ? downloadLimit : UserProfile::Unlimited,
                                   uploadLimit > 0 ? uploadLimit : UserProfile::Unlimited,
                                   totalLimit > 0 ? totalLimit : UserProfile::Unlimited}),
                callback);
        });
}

static const char *DetailSelect =
    "SELECT up.id, up.user_id, up.profile_id, up.status, up.assigned_at, up.started_at, up.expires_at, up.ended_at, "
    "up.download_remaining, up.upload_remaining, up.total_remaining, p.name, p.name_for_users, p.validity_seconds, "
    "p.download_limit, p.upload_limit, p.total_limit, p.rate_limit "
    "FROM user_profiles up JOIN profiles p ON p.id = up.profile_id ";

static UserProfileDetail MapDetail(const DatabaseResult &result, size_t row)
{
    UserProfileDetail detail;
    detail.userProfile = MapUserProfile(result, row);
    detail.profileName = result.At(row, "name").AsString();
    detail.nameForUsers = result.At(row, "name_for_users").AsString();
    detail.validitySeconds = result.At(row, "validity_seconds").AsInt64();
    detail.downloadLimit = result.At(row, "download_limit").AsInt64();
    detail.uploadLimit = result.At(row, "upload_limit").AsInt64();
    detail.totalLimit = result.At(row, "total_limit").AsInt64();
    detail.rateLimit = result.At(row, "rate_limit").AsString();
    return detail;
}

void UserProfileRepository::ListDetailedByUser(int64_t userId, RepositoryCallback<std::vector<UserProfileDetail>> callback)
{
    QueryRows<UserProfileDetail>(DatabaseStatement(std::string(DetailSelect) + "WHERE up.user_id = ? ORDER BY up.id DESC", {userId}),
                                 MapDetail, std::move(callback));
}

void UserProfileRepository::ListDetailedByUsers(const std::vector<int64_t> &userIds, RepositoryCallback<std::vector<UserProfileDetail>> callback)
{
    if (userIds.empty()) {
        callback(RepositoryResult<std::vector<UserProfileDetail>>::Success({}));
        return;
    }
    std::string marks;
    std::vector<DatabaseValue> values;
    for (int64_t id : userIds) {
        marks += marks.empty() ? "?" : ", ?";
        values.emplace_back(id);
    }
    QueryRows<UserProfileDetail>(DatabaseStatement(std::string(DetailSelect) + "WHERE up.user_id IN (" + marks + ") ORDER BY up.id DESC",
                                                   std::move(values)),
                                 MapDetail, std::move(callback));
}

void UserProfileRepository::DeleteAllForUser(int64_t userId, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM user_profiles WHERE user_id = ?", {userId}), std::move(callback));
}

void UserProfileRepository::StatusCounts(int64_t ownerId, int64_t now, RepositoryCallback<UserStatusCounts> callback)
{
    // every user falls into exactly one group, by its profiles
    Run(DatabaseStatement(
            "SELECT category, COUNT(*) AS n, SUM(total_download) AS d, SUM(total_upload) AS u FROM ("
            " SELECT u.id, u.total_download, u.total_upload, CASE"
            "  WHEN NOT EXISTS (SELECT 1 FROM user_profiles x WHERE x.user_id = u.id) THEN 'noProfile'"
            "  WHEN EXISTS (SELECT 1 FROM user_profiles x WHERE x.user_id = u.id AND x.status = 'active' "
            "   AND (x.expires_at = 0 OR x.expires_at > ?) AND x.download_remaining <> 0 AND x.upload_remaining <> 0 "
            "   AND x.total_remaining <> 0) THEN 'active'"
            "  WHEN EXISTS (SELECT 1 FROM user_profiles x WHERE x.user_id = u.id AND x.status = 'waiting') THEN 'unused'"
            "  ELSE 'expired' END AS category"
            " FROM users u WHERE u.owner_id = ?) t GROUP BY category",
            {now, ownerId}),
        [this, ownerId, callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<UserStatusCounts>::Failure(result.Error()));
                return;
            }
            UserStatusCounts counts;
            for (size_t row = 0; row < result.RowCount(); ++row) {
                const std::string category = result.At(row, "category").AsString();
                UserStatusCounts::Group group{result.At(row, "n").AsInt64(), result.At(row, "d").AsInt64(), result.At(row, "u").AsInt64()};
                if (category == "active") counts.active = group;
                else if (category == "unused") counts.unused = group;
                else if (category == "expired") counts.expired = group;
                else counts.noProfile = group;
            }
            Run(DatabaseStatement("SELECT COUNT(*) AS n FROM users WHERE owner_id = ? AND enable = 0", {ownerId}),
                [counts, callback](DatabaseResult &&disabled) mutable {
                    if (disabled.Ok() && disabled.RowCount() == 1)
                        counts.disabled = disabled.At(0, "n").AsInt64();
                    callback(RepositoryResult<UserStatusCounts>::Success(counts));
                });
        });
}

void UserProfileRepository::ListByUser(int64_t userId, RepositoryCallback<std::vector<UserProfile>> callback)
{
    QueryRows<UserProfile>(DatabaseStatement(std::string("SELECT ") + UserProfileColumns +
                                             " FROM user_profiles WHERE user_id = ? ORDER BY id",
                                             {userId}),
                           MapUserProfile, std::move(callback));
}

// A profile that can serve the user at `now`: it still waits for its first use, or it is active with time and
// traffic left. (An active one that is used up is skipped even before it is marked expired.)
static const char *UsableCondition =
    "(status = 'waiting' OR (status = 'active' AND (expires_at = 0 OR expires_at > ?) "
    "AND download_remaining <> 0 AND upload_remaining <> 0 AND total_remaining <> 0))";

void UserProfileRepository::FindCurrent(int64_t userId, int64_t now, RepositoryCallback<std::optional<UserProfile>> callback)
{
    QueryOne<UserProfile>(
        DatabaseStatement(std::string("SELECT ") + UserProfileColumns + " FROM user_profiles WHERE user_id = ? AND " +
                              UsableCondition + " ORDER BY CASE status WHEN 'active' THEN 0 ELSE 1 END, id LIMIT 1",
                          {userId, now}),
        MapUserProfile, std::move(callback));
}

void UserProfileRepository::CountWaiting(int64_t userId, int64_t exceptId, RepositoryCallback<int64_t> callback)
{
    Run(DatabaseStatement("SELECT COUNT(*) AS n FROM user_profiles WHERE user_id = ? AND status = 'waiting' AND id <> ?",
                          {userId, exceptId}),
        [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(result.At(0, "n").AsInt64()));
        });
}

void UserProfileRepository::ActivateNext(int64_t userId, RepositoryCallback<std::optional<UserProfile>> callback)
{
    Run(DatabaseStatement("SELECT up.id, p.validity_seconds FROM user_profiles up JOIN profiles p ON p.id = up.profile_id "
                          "WHERE up.user_id = ? AND up.status = 'waiting' ORDER BY up.id LIMIT 1",
                          {userId}),
        [this, userId, callback](DatabaseResult &&next) {
            if (!next.Ok()) {
                callback(RepositoryResult<std::optional<UserProfile>>::Failure(next.Error()));
                return;
            }
            if (next.RowCount() == 0) {
                FindCurrent(userId, Now(), callback);       // nothing waits: maybe another session already started one
                return;
            }
            const int64_t id = next.At(0, "id").AsInt64();
            Start(id, next.At(0, "validity_seconds").AsInt64(), [this, userId, callback](RepositoryResult<int64_t> &&started) {
                if (!started.ok) {
                    callback(RepositoryResult<std::optional<UserProfile>>::Failure(started.error));
                    return;
                }
                FindCurrent(userId, Now(), callback);
            });
        });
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
    const int64_t totalBytes = downloadBytes + uploadBytes;
    Run(DatabaseStatement("UPDATE user_profiles SET "
                          "download_remaining = CASE WHEN download_remaining < 0 THEN download_remaining "
                          "WHEN download_remaining > ? THEN download_remaining - ? ELSE 0 END, "
                          "upload_remaining = CASE WHEN upload_remaining < 0 THEN upload_remaining "
                          "WHEN upload_remaining > ? THEN upload_remaining - ? ELSE 0 END, "
                          "total_remaining = CASE WHEN total_remaining < 0 THEN total_remaining "
                          "WHEN total_remaining > ? THEN total_remaining - ? ELSE 0 END "
                          "WHERE id = ?",
                          {downloadBytes, downloadBytes, uploadBytes, uploadBytes, totalBytes, totalBytes, userProfileId}),
        [this, userProfileId, downloadBytes, uploadBytes, callback](DatabaseResult &&updated) {
            if (!updated.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(updated.Error()));
                return;
            }
            const int64_t changed = updated.AffectedRows();
            // all-time totals of the user, then: a used up profile is expired at once
            Run(DatabaseStatement("UPDATE users SET total_download = total_download + ?, total_upload = total_upload + ? "
                                  "WHERE id = (SELECT user_id FROM user_profiles WHERE id = ?)",
                                  {downloadBytes, uploadBytes, userProfileId}),
                [this, userProfileId, changed, callback](DatabaseResult &&) {
                    Run(DatabaseStatement("UPDATE user_profiles SET status = 'expired', ended_at = ? WHERE id = ? AND status = 'active' "
                                          "AND (download_remaining = 0 OR upload_remaining = 0 OR total_remaining = 0)",
                                          {Now(), userProfileId}),
                        [changed, callback](DatabaseResult &&) { callback(RepositoryResult<int64_t>::Success(changed)); });
                });
        });
}

void UserProfileRepository::SetStatus(int64_t userProfileId, UserProfileStatus status, RepositoryCallback<int64_t> callback)
{
    // the moment a profile expires is recorded; going back to another status clears it
    ExecuteForCount(DatabaseStatement("UPDATE user_profiles SET status = ?, ended_at = ? WHERE id = ?",
                                      {UserProfileStatusName(status), status == UserProfileStatus::Expired ? Now() : int64_t(0),
                                       userProfileId}),
                    std::move(callback));
}

void UserProfileRepository::ExpireFinished(int64_t now, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE user_profiles SET status = 'expired', "
                                      "ended_at = CASE WHEN expires_at > 0 AND expires_at <= ? THEN expires_at ELSE ? END "
                                      "WHERE status = 'active' AND "
                                      "((expires_at > 0 AND expires_at <= ?) OR download_remaining = 0 OR upload_remaining = 0 "
                                      "OR total_remaining = 0)",
                                      {now, now, now}),
                    std::move(callback));
}

void UserProfileRepository::Delete(int64_t userProfileId, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM user_profiles WHERE id = ?", {userProfileId}), std::move(callback));
}

} // namespace mikrobase
