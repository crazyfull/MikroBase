#ifndef MIKROBASE_POSTGRESCONNECTION_H
#define MIKROBASE_POSTGRESCONNECTION_H

#include <string>
#include <unordered_map>

#include "DatabaseConfig.h"
#include "DatabaseConnection.h"

struct pg_conn;

namespace mikrobase {

// PostgreSQL connection (libpq). SQL is written with "?" placeholders like for SQLite;
// they are rewritten to $1, $2, ... here. A lost connection is re-established before the next statement.
class PostgresConnection : public DatabaseConnection
{
public:
    explicit PostgresConnection(const DatabaseConfig &config);
    ~PostgresConnection() override;

    bool Open(std::string &error) override;
    void Close() override;
    DatabaseType Type() const override { return DatabaseType::Postgres; }
    DatabaseResult Execute(const DatabaseStatement &statement) override;

    // "a = ? AND b = ?" -> "a = $1 AND b = $2" (question marks inside '...' and "..." are kept).
    static std::string ConvertPlaceholders(const std::string &sql);

private:
    bool EnsureConnected(std::string &error);
    const std::string &CachedSql(const std::string &sql);

    DatabaseConfig m_config;
    pg_conn *m_conn = nullptr;
    std::unordered_map<std::string, std::string> m_sqlCache;
};

} // namespace mikrobase

#endif // MIKROBASE_POSTGRESCONNECTION_H
