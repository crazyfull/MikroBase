#ifndef MIKROBASE_DATABASETABLES_H
#define MIKROBASE_DATABASETABLES_H

#include <string>
#include <vector>

namespace mikrobase {

// One table of the MikroBase schema as the copier and the backups see it.
struct DatabaseTable
{
    const char *name;
    std::vector<std::string> columns;   // the first one is "id" (integer key) except for router_stats and settings
    bool hasId;
    // WHERE condition (one "?" = the owner id) that selects the rows of one owner; nullptr = not owner data.
    const char *ownerFilter;
};

// Every table, parents before children. A new table or column of the schema must be added here (the copier and
// the backups only know these).
const std::vector<DatabaseTable> &DatabaseTables();

} // namespace mikrobase

#endif // MIKROBASE_DATABASETABLES_H
