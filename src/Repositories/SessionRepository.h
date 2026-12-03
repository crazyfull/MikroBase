#ifndef MIKROBASE_SESSIONREPOSITORY_H
#define MIKROBASE_SESSIONREPOSITORY_H

#include <string>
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

    // Housekeeping: deletes ended sessions older than the time. Value: how many.
    void DeleteEndedBefore(int64_t endedBefore, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONREPOSITORY_H
