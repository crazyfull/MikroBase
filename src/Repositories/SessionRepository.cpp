#include "SessionRepository.h"

namespace mikrobase {

static const char *SessionColumns =
    "id, owner_id, user_id, router_id, username, acct_session_id, framed_ip, calling_station_id, started_at, "
    "last_update, ended_at, download_bytes, upload_bytes, terminate_cause, active";

static SessionRecord MapSession(const DatabaseResult &result, size_t row)
{
    SessionRecord session;
    session.id = result.At(row, "id").AsInt64();
    session.ownerId = result.At(row, "owner_id").AsInt64();
    session.userId = result.At(row, "user_id").AsInt64();
    session.routerId = result.At(row, "router_id").AsInt64();
    session.username = result.At(row, "username").AsString();
    session.acctSessionId = result.At(row, "acct_session_id").AsString();
    session.framedIp = result.At(row, "framed_ip").AsString();
    session.callingStationId = result.At(row, "calling_station_id").AsString();
    session.startedAt = result.At(row, "started_at").AsInt64();
    session.lastUpdate = result.At(row, "last_update").AsInt64();
    session.endedAt = result.At(row, "ended_at").AsInt64();
    session.downloadBytes = result.At(row, "download_bytes").AsInt64();
    session.uploadBytes = result.At(row, "upload_bytes").AsInt64();
    session.terminateCause = result.At(row, "terminate_cause").AsString();
    session.active = result.At(row, "active").AsBool();
    return session;
}

void SessionRepository::Insert(const SessionRecord &session, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    InsertReturningId(
        DatabaseStatement("INSERT INTO sessions(owner_id, user_id, router_id, username, acct_session_id, framed_ip, "
                          "calling_station_id, started_at, last_update, download_bytes, upload_bytes, active) "
                          "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1) RETURNING id",
                          {session.ownerId, session.userId, session.routerId, session.username, session.acctSessionId,
                           session.framedIp, session.callingStationId, session.startedAt > 0 ? session.startedAt : now,
                           now, session.downloadBytes, session.uploadBytes}),
        std::move(callback));
}

void SessionRepository::UpdateAccounting(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes,
                                         int64_t uploadBytes, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE sessions SET download_bytes = ?, upload_bytes = ?, last_update = ? "
                                      "WHERE router_id = ? AND acct_session_id = ? AND active = 1",
                                      {downloadBytes, uploadBytes, Now(), routerId, acctSessionId}),
                    std::move(callback));
}

void SessionRepository::Close(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes, int64_t uploadBytes,
                              const std::string &terminateCause, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    ExecuteForCount(DatabaseStatement("UPDATE sessions SET download_bytes = ?, upload_bytes = ?, last_update = ?, ended_at = ?, "
                                      "terminate_cause = ?, active = 0 "
                                      "WHERE router_id = ? AND acct_session_id = ? AND active = 1",
                                      {downloadBytes, uploadBytes, now, now, terminateCause, routerId, acctSessionId}),
                    std::move(callback));
}

void SessionRepository::UpdateClosedBytes(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes,
                                          int64_t uploadBytes, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("UPDATE sessions SET download_bytes = ?, upload_bytes = ? "
                                      "WHERE router_id = ? AND acct_session_id = ? AND active = 0",
                                      {downloadBytes, uploadBytes, routerId, acctSessionId}),
                    std::move(callback));
}

void SessionRepository::CloseById(int64_t sessionId, const std::string &terminateCause, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    ExecuteForCount(DatabaseStatement("UPDATE sessions SET last_update = ?, ended_at = ?, terminate_cause = ?, active = 0 "
                                      "WHERE id = ? AND active = 1",
                                      {now, now, terminateCause, sessionId}),
                    std::move(callback));
}

void SessionRepository::LoadActive(RepositoryCallback<std::vector<SessionRecord>> callback)
{
    QueryRows<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns +
                                               " FROM sessions WHERE active = 1 ORDER BY started_at, id"),
                             MapSession, std::move(callback));
}

void SessionRepository::ListByUser(int64_t ownerId, int64_t userId, int64_t limit,
                                   RepositoryCallback<std::vector<SessionRecord>> callback)
{
    QueryRows<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns +
                                               " FROM sessions WHERE owner_id = ? AND user_id = ? ORDER BY id DESC LIMIT ?",
                                               {ownerId, userId, limit}),
                             MapSession, std::move(callback));
}

void SessionRepository::ListByUserBefore(int64_t ownerId, int64_t userId, int64_t beforeId, int64_t limit,
                                         RepositoryCallback<std::vector<SessionRecord>> callback)
{
    QueryRows<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns +
                                               " FROM sessions WHERE owner_id = ? AND user_id = ? AND (? <= 0 OR id < ?) ORDER BY id DESC LIMIT ?",
                                               {ownerId, userId, beforeId, beforeId, limit}),
                             MapSession, std::move(callback));
}

void SessionRepository::ListActiveByOwner(int64_t ownerId, int64_t limit, int64_t offset,
                                          RepositoryCallback<std::vector<SessionRecord>> callback)
{
    QueryRows<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns +
                                               " FROM sessions WHERE owner_id = ? AND active = 1 ORDER BY id DESC LIMIT ? OFFSET ?",
                                               {ownerId, limit, offset}),
                             MapSession, std::move(callback));
}

void SessionRepository::CountActiveByOwner(int64_t ownerId, RepositoryCallback<int64_t> callback)
{
    Run(DatabaseStatement("SELECT COUNT(*) AS n FROM sessions WHERE owner_id = ? AND active = 1", {ownerId}),
        [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(result.At(0, "n").AsInt64()));
        });
}

void SessionRepository::ListRecentByOwner(int64_t ownerId, int64_t limit, int64_t offset,
                                          RepositoryCallback<std::vector<SessionRecord>> callback)
{
    QueryRows<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns +
                                               " FROM sessions WHERE owner_id = ? ORDER BY id DESC LIMIT ? OFFSET ?",
                                               {ownerId, limit, offset}),
                             MapSession, std::move(callback));
}

void SessionRepository::FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<SessionRecord>> callback)
{
    QueryOne<SessionRecord>(DatabaseStatement(std::string("SELECT ") + SessionColumns + " FROM sessions WHERE id = ? AND owner_id = ?",
                                              {id, ownerId}),
                            MapSession, std::move(callback));
}

void SessionRepository::CountActiveByUsers(const std::vector<int64_t> &userIds, RepositoryCallback<std::map<int64_t, int64_t>> callback)
{
    if (userIds.empty()) {
        callback(RepositoryResult<std::map<int64_t, int64_t>>::Success({}));
        return;
    }
    std::string marks;
    std::vector<DatabaseValue> values;
    for (int64_t id : userIds) {
        marks += marks.empty() ? "?" : ", ?";
        values.emplace_back(id);
    }
    Run(DatabaseStatement("SELECT user_id, COUNT(*) AS n FROM sessions WHERE active = 1 AND user_id IN (" + marks + ") GROUP BY user_id",
                          std::move(values)),
        [callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<std::map<int64_t, int64_t>>::Failure(result.Error()));
                return;
            }
            std::map<int64_t, int64_t> counts;
            for (size_t row = 0; row < result.RowCount(); ++row)
                counts[result.At(row, "user_id").AsInt64()] = result.At(row, "n").AsInt64();
            callback(RepositoryResult<std::map<int64_t, int64_t>>::Success(std::move(counts)));
        });
}

void SessionRepository::TrimUser(int64_t userId, int64_t keep, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM sessions WHERE user_id = ? AND active = 0 AND id NOT IN "
                                      "(SELECT id FROM sessions WHERE user_id = ? AND active = 0 ORDER BY id DESC LIMIT ?)",
                                      {userId, userId, keep}),
                    std::move(callback));
}

void SessionRepository::DeleteEndedBefore(int64_t endedBefore, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM sessions WHERE active = 0 AND ended_at < ?", {endedBefore}),
                    std::move(callback));
}

} // namespace mikrobase
