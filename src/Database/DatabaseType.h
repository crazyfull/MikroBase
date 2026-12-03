#ifndef MIKROBASE_DATABASETYPE_H
#define MIKROBASE_DATABASETYPE_H

#include <string>

namespace mikrobase {

enum class DatabaseType {
    Sqlite,
    Postgres
};

// "sqlite" / "postgres"
const char *DatabaseTypeName(DatabaseType type);

// Accepts "sqlite", "postgres", "postgresql" (any case). Returns false for anything else.
bool ParseDatabaseType(const std::string &text, DatabaseType &type);

} // namespace mikrobase

#endif // MIKROBASE_DATABASETYPE_H
