#ifndef MIKROBASE_DATABASESEEDER_H
#define MIKROBASE_DATABASESEEDER_H

#include <string>

#include "Database/Database.h"

namespace mikrobase {

// Fills a new database with what MikroBase needs to start: the main owner (admin / admin, flagged so the
// panel can suggest a new password) and the default settings. Existing rows are never changed.
// Blocking; run it after SchemaMigrator.
class DatabaseSeeder
{
public:
    explicit DatabaseSeeder(Database &database) : m_database(database) {}

    bool Seed(std::string &error);

private:
    Database &m_database;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASESEEDER_H
