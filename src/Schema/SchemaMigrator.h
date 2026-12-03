#ifndef MIKROBASE_SCHEMAMIGRATOR_H
#define MIKROBASE_SCHEMAMIGRATOR_H

#include <string>

#include "Database/Database.h"

namespace mikrobase {

// Brings the database to the newest schema. Applied migrations are recorded in the schema_migrations
// table, so running it again on every start is safe. Blocking: call it at startup, before the servers start.
class SchemaMigrator
{
public:
    explicit SchemaMigrator(Database &database) : m_database(database) {}

    bool Migrate(std::string &error);

    // Version of the newest applied migration, 0 for an empty database.
    int64_t CurrentVersion(std::string &error);

    // Replaces the database specific parts of a script ("{PK}").
    static std::string ApplyDialect(const std::string &sql, DatabaseType type);

private:
    Database &m_database;
};

} // namespace mikrobase

#endif // MIKROBASE_SCHEMAMIGRATOR_H
