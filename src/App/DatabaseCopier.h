#ifndef MIKROBASE_DATABASECOPIER_H
#define MIKROBASE_DATABASECOPIER_H

#include <string>

#include "Database/Database.h"

namespace mikrobase {

// Copies every table of one MikroBase database into another one (SQLite <-> PostgreSQL), keeping the ids.
// Blocking; the target must have the current schema and be empty. The source is only read.
class DatabaseCopier
{
public:
    // True when the target has no rows in any MikroBase table.
    static bool IsEmpty(Database &target, std::string &error);

    // Copies the rows (in foreign key order, in transactions of a few hundred rows) and, for PostgreSQL,
    // moves the id sequences behind the copied ids.
    // ownerId > 0: only the rows of that owner (see DatabaseTable::ownerFilter); its owners row only with includeOwnerRow.
    static bool Copy(Database &source, Database &target, std::string &error, int64_t ownerId = 0, bool includeOwnerRow = false);

    // Deletes the rows of every table (ownerId = 0, except the cloud settings) or of one owner (not its owners row).
    static bool Clear(Database &target, std::string &error, int64_t ownerId = 0);
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASECOPIER_H
