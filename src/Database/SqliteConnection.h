#ifndef MIKROBASE_SQLITECONNECTION_H
#define MIKROBASE_SQLITECONNECTION_H

#include <string>
#include <unordered_map>

#include "DatabaseConfig.h"
#include "DatabaseConnection.h"

struct sqlite3;
struct sqlite3_stmt;

namespace mikrobase {

// SQLite connection: WAL journal, prepared statements cached per connection.
// A reader connection is opened with "query_only", so it can never write by mistake.
class SqliteConnection : public DatabaseConnection
{
public:
    SqliteConnection(const DatabaseConfig &config, bool readerOnly);
    ~SqliteConnection() override;

    bool Open(std::string &error) override;
    void Close() override;
    DatabaseType Type() const override { return DatabaseType::Sqlite; }
    DatabaseResult Execute(const DatabaseStatement &statement) override;

protected:
    // IMMEDIATE takes the write lock at once, so a transaction never fails half way with SQLITE_BUSY.
    const char *BeginSql() const override { return "BEGIN IMMEDIATE"; }

private:
    DatabaseResult ExecuteScript(const std::string &sql);
    sqlite3_stmt *GetStatement(const std::string &sql, std::string &error);
    void ClearStatementCache();

    DatabaseConfig m_config;
    bool m_readerOnly;
    sqlite3 *m_db = nullptr;
    std::unordered_map<std::string, sqlite3_stmt *> m_statementCache;
};

} // namespace mikrobase

#endif // MIKROBASE_SQLITECONNECTION_H
