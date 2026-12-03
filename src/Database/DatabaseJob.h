#ifndef MIKROBASE_DATABASEJOB_H
#define MIKROBASE_DATABASEJOB_H

#include <functional>
#include <vector>

#include "DatabaseResult.h"
#include "DatabaseStatement.h"

namespace mikrobase {

// Called on a database worker thread when the job is finished (successfully or not).
// Keep it short: do not block in it, and from a netRector reactor use reactor.post() to go back to the reactor thread.
using DatabaseCallback = std::function<void(DatabaseResult &&)>;

// What a worker takes from the queue: one statement, or several statements that run in one transaction.
struct DatabaseJob
{
    std::vector<DatabaseStatement> statements;
    bool transaction = false;
    DatabaseCallback callback;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASEJOB_H
