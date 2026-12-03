#ifndef MIKROBASE_DATABASECONNECTION_H
#define MIKROBASE_DATABASECONNECTION_H

#include <string>
#include <vector>

#include "DatabaseResult.h"
#include "DatabaseStatement.h"
#include "DatabaseType.h"

namespace mikrobase {

// One blocking connection to a database. It is used by exactly one worker thread, so it needs no locking.
// SqliteConnection and PostgresConnection implement it; everything else in MikroBase only sees this class.
class DatabaseConnection
{
public:
    virtual ~DatabaseConnection() = default;

    virtual bool Open(std::string &error) = 0;
    virtual void Close() = 0;
    virtual DatabaseType Type() const = 0;

    // Runs one statement (or one script). Never throws: failures are reported in the result.
    virtual DatabaseResult Execute(const DatabaseStatement &statement) = 0;

    // Runs the statements in one transaction: all of them or none. The result is the one of the last
    // statement, or the first failure (after ROLLBACK).
    DatabaseResult ExecuteTransaction(const std::vector<DatabaseStatement> &statements);

protected:
    virtual const char *BeginSql() const { return "BEGIN"; }
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASECONNECTION_H
