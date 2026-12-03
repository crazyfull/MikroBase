#ifndef MIKROBASE_DATABASECONNECTIONFACTORY_H
#define MIKROBASE_DATABASECONNECTIONFACTORY_H

#include <memory>

#include "DatabaseConfig.h"
#include "DatabaseConnection.h"

namespace mikrobase {

// The only place that knows which concrete connection class belongs to which DatabaseType.
class DatabaseConnectionFactory
{
public:
    // readerOnly matters for SQLite (the connection is opened "query_only").
    static std::unique_ptr<DatabaseConnection> Create(const DatabaseConfig &config, bool readerOnly);
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASECONNECTIONFACTORY_H
