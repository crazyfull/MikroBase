#ifndef MIKROBASE_BACKUPARCHIVE_H
#define MIKROBASE_BACKUPARCHIVE_H

#include <cstdint>
#include <string>

#include "Database/Database.h"

namespace mikrobase {

// What is inside a backup file.
struct BackupMeta
{
    std::string scope;          // "full" (every owner) or "owner" (the data of one owner)
    int64_t ownerId = 0;        // scope "owner": whose data
    std::string ownerName;
    std::string createdBy;
    int64_t createdAt = 0;
    int64_t schemaVersion = 0;
};

// A backup is a SQLite file with the schema of MikroBase and the rows of the backed up owner (or of everybody).
// It does not matter whether the live database is SQLite or PostgreSQL: the file can be restored into either.
// All functions block (run them on a worker thread, never on the reactor) and fill `error` when they fail.
class BackupArchive
{
public:
    // Writes `path` (an existing file is replaced). ownerId 0 = everything (without the cloud settings).
    static bool Create(Database &live, int64_t ownerId, const BackupMeta &meta, const std::string &path, std::string &error);

    // Opens a backup file (it is brought to the current schema when it is older). Fails for a newer schema.
    static bool Open(const std::string &path, Database &archive, BackupMeta &meta, std::string &error);

    // Replaces the data of one owner in the live database (its users, profiles, routers, sessions, traffic and the
    // addresses / name of its panel) with the data of the archive. A copy of the current data is made first and put
    // back when anything fails, so the owner never ends up with half of its data.
    static bool RestoreOwner(Database &live, Database &archive, int64_t ownerId, const std::string &workFolder, std::string &error);

    // Replaces the whole database (except the cloud settings). Same safety copy. The caller restarts MikroBase.
    static bool RestoreFull(Database &live, Database &archive, const std::string &workFolder, std::string &error);
};

} // namespace mikrobase

#endif // MIKROBASE_BACKUPARCHIVE_H
