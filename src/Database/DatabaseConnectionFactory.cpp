#include "DatabaseConnectionFactory.h"

#include "PostgresConnection.h"
#include "SqliteConnection.h"

namespace mikrobase {

std::unique_ptr<DatabaseConnection> DatabaseConnectionFactory::Create(const DatabaseConfig &config, bool readerOnly)
{
    if (config.type == DatabaseType::Postgres)
        return std::make_unique<PostgresConnection>(config);
    return std::make_unique<SqliteConnection>(config, readerOnly);
}

} // namespace mikrobase
