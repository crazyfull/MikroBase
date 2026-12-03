#include "DatabaseConnection.h"

namespace mikrobase {

DatabaseResult DatabaseConnection::ExecuteTransaction(const std::vector<DatabaseStatement> &statements)
{
    DatabaseResult begin = Execute(DatabaseStatement(BeginSql()));
    if (!begin.Ok())
        return begin;

    DatabaseResult last;
    int64_t affected = 0;
    for (const DatabaseStatement &statement : statements) {
        last = Execute(statement);
        if (!last.Ok()) {
            Execute(DatabaseStatement("ROLLBACK"));
            return last;
        }
        affected += last.AffectedRows();
    }

    DatabaseResult commit = Execute(DatabaseStatement("COMMIT"));
    if (!commit.Ok()) {
        Execute(DatabaseStatement("ROLLBACK"));
        return commit;
    }

    last.SetAffectedRows(affected);
    return last;
}

} // namespace mikrobase
