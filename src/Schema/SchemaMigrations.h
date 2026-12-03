#ifndef MIKROBASE_SCHEMAMIGRATIONS_H
#define MIKROBASE_SCHEMAMIGRATIONS_H

#include <cstdint>
#include <vector>

namespace mikrobase {

struct SchemaMigration
{
    int64_t version;
    const char *name;
    // SQL script; "{PK}" stands for the auto-increment primary key column definition of the database.
    const char *sql;
};

// All migrations in the order they are applied. A migration that was released is never edited:
// a change of the schema is a new migration with the next version number.
const std::vector<SchemaMigration> &SchemaMigrationList();

} // namespace mikrobase

#endif // MIKROBASE_SCHEMAMIGRATIONS_H
