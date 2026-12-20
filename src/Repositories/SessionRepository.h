#ifndef MIKROBASE_SESSIONREPOSITORY_H
#define MIKROBASE_SESSIONREPOSITORY_H

#include <optional>
#include <string>
#include <map>
#include <vector>

#include "Models/SessionRecord.h"
#include "RepositoryBase.h"

namespace mikrobase {

// Stores accounting sessions. MikroBase writes here and reads only to restore the online sessions after a
// restart (LoadActive) and for the panel's reports; the RADIUS hot path works on the in-memory list.
class SessionRepository : private RepositoryBase
{
public:
    explicit SessionRepository(Database &database) : RepositoryBase(database) {}

    void Insert(const SessionRecord &session, RepositoryCallback<int64_t> callback);   // value: new id

    // Accounting-Request Interim-Update: totals so far (bytes), not increments.
    void UpdateAccounting(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes, int64_t uploadBytes,
                          RepositoryCallback<int64_t> callback);

    // Accounting-Request Stop, or a session MikroBase killed itself.
    void Close(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes, int64_t uploadBytes,
               const std::string &terminateCause, RepositoryCallback<int64_t> callback);

    // Every session still marked active, oldest first (restores the in-memory list at startup).
    void LoadActive(RepositoryCallback<std::vector<SessionRecord>> callback);

    // Newest sessions of one user, for the panel.
    void ListByUser(int64_t ownerId, int64_t userId, int64_t limit, RepositoryCallback<std::vector<SessionRecord>> callback);
    // The newest first; `beforeId` > 0 continues after the last row of the previous page (ids only grow, so no offset is needed).
    void ListByUserBefore(int64_t ownerId, int64_t userId, int64_t beforeId, int64_t limit, RepositoryCallback<std::vector<SessionRecord>> callback);

    // The owner's sessions that are online now / the newest sessions (online or ended), for the panel.
    void ListActiveByOwner(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<SessionRecord>> callback);
    void CountActiveByOwner(int64_t ownerId, RepositoryCallback<int64_t> callback);
    void ListRecentByOwner(int64_t ownerId, int64_t limit, int64_t offset, RepositoryCallback<std::vector<SessionRecord>> callback);
    // One session of the owner by row id (nothing when it is somebody else's).
    // Closes a row that is still "active" by its id (a zombie: nothing online in memory belongs to it).
    // The router's final counters of a session that was closed earlier (killed by us).
    void UpdateClosedBytes(int64_t routerId, const std::string &acctSessionId, int64_t downloadBytes, int64_t uploadBytes,
                           RepositoryCallback<int64_t> callback);
    void CloseById(int64_t sessionId, const std::string &terminateCause, RepositoryCallback<int64_t> callback);
    void FindById(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<SessionRecord>> callback);

    // Housekeeping: deletes ended sessions older than the time. Value: how many.
    // Keeps only the newest `keep` ended sessions of the user (the active ones are never removed).
    // Online sessions of each of these users (users without any are missing from the map).
    void CountActiveByUsers(const std::vector<int64_t> &userIds, RepositoryCallback<std::map<int64_t, int64_t>> callback);
    void TrimUser(int64_t userId, int64_t keep, RepositoryCallback<int64_t> callback);
    void DeleteEndedBefore(int64_t endedBefore, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONREPOSITORY_H
