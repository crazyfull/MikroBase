#include "BackupArchive.h"

#include <cstdio>
#include <ctime>

#include "App/DatabaseCopier.h"
#include "App/DatabaseTables.h"
#include "Schema/SchemaMigrator.h"
#include "Schema/SchemaMigrations.h"

namespace mikrobase {

namespace {

const char *kMeta = "backup.meta.";

DatabaseConfig SqliteConfig(const std::string &path)
{
    DatabaseConfig config;
    config.type = DatabaseType::Sqlite;
    config.sqlitePath = path;
    config.writerWorkers = 1;
    config.readerWorkers = 1;
    config.ApplyDefaults();
    return config;
}

bool SetMeta(Database &archive, const std::string &name, const std::string &value, std::string &error)
{
    DatabaseResult result = archive.Execute(DatabaseStatement("INSERT INTO settings (name, value) VALUES (?, ?)", {kMeta + name, value}));
    if (!result.Ok())
        error = "cannot write the backup information: " + result.Error();
    return result.Ok();
}

std::string GetMeta(Database &archive, const std::string &name)
{
    DatabaseResult result = archive.Execute(DatabaseStatement("SELECT value FROM settings WHERE name = ?", {kMeta + name}));
    return result.Ok() && result.RowCount() == 1 ? result.At(0, "value").AsString() : std::string();
}

int64_t CurrentSchemaVersion()
{
    int64_t newest = 0;
    for (const SchemaMigration &migration : SchemaMigrationList())
        if (migration.version > newest)
            newest = migration.version;
    return newest;
}

// Only the owner columns that describe the panel are restored; the login (username, password, enable) stays.
bool RestoreOwnerRow(Database &live, Database &archive, int64_t ownerId, std::string &error)
{
    DatabaseResult row = archive.Execute(DatabaseStatement(
        "SELECT name, panel_host, panel_path, portal_host, portal_path, clean_days FROM owners WHERE id = ?", {ownerId}));
    if (!row.Ok() || row.RowCount() != 1) {
        error = "this backup has no data of your panel";
        return false;
    }
    DatabaseResult written = live.Execute(DatabaseStatement(
        "UPDATE owners SET name = ?, panel_host = ?, panel_path = ?, portal_host = ?, portal_path = ?, clean_days = ? WHERE id = ?",
        {row.At(0, "name"), row.At(0, "panel_host"), row.At(0, "panel_path"), row.At(0, "portal_host"), row.At(0, "portal_path"),
         row.At(0, "clean_days"), ownerId}));
    if (!written.Ok()) {
        error = "cannot restore the addresses of the panel: " + written.Error();
        return false;
    }
    return true;
}

bool OwnerExists(Database &db, int64_t ownerId)
{
    DatabaseResult row = db.Execute(DatabaseStatement("SELECT id FROM owners WHERE id = ?", {ownerId}));
    return row.Ok() && row.RowCount() == 1;
}

} // namespace

bool BackupArchive::Create(Database &live, int64_t ownerId, const BackupMeta &meta, const std::string &path, std::string &error)
{
    std::remove(path.c_str());
    std::remove((path + "-wal").c_str());
    std::remove((path + "-shm").c_str());
    {
        Database archive;
        if (!archive.Open(SqliteConfig(path), error))
            return false;
        SchemaMigrator migrator(archive);
        if (!migrator.Migrate(error))
            return false;
        // the owner row is copied too (name and addresses of the panel are part of "the settings of the panel")
        if (!DatabaseCopier::Copy(live, archive, error, ownerId, true))
            return false;
        archive.Execute(DatabaseStatement("DELETE FROM settings WHERE name LIKE 'cloud.%'"));
        if (!SetMeta(archive, "scope", ownerId > 0 ? "owner" : "full", error) ||
            !SetMeta(archive, "owner_id", std::to_string(ownerId), error) ||
            !SetMeta(archive, "owner_name", meta.ownerName, error) ||
            !SetMeta(archive, "created_by", meta.createdBy, error) ||
            !SetMeta(archive, "created_at", std::to_string(meta.createdAt ? meta.createdAt : static_cast<int64_t>(std::time(nullptr))), error) ||
            !SetMeta(archive, "schema_version", std::to_string(CurrentSchemaVersion()), error))
            return false;
        // everything must be inside the one file (the -wal file is deleted below)
        DatabaseResult flushed = archive.Execute(DatabaseStatement("PRAGMA wal_checkpoint(TRUNCATE)"));
        if (!flushed.Ok()) {
            error = "cannot finish the backup file: " + flushed.Error();
            return false;
        }
        archive.Close();
    }
    std::remove((path + "-wal").c_str());
    std::remove((path + "-shm").c_str());
    return true;
}

bool BackupArchive::Open(const std::string &path, Database &archive, BackupMeta &meta, std::string &error)
{
    if (std::FILE *file = std::fopen(path.c_str(), "rb"))
        std::fclose(file);
    else {
        error = "the backup file cannot be read";
        return false;
    }
    if (!archive.Open(SqliteConfig(path), error))
        return false;
    DatabaseResult info = archive.Execute(DatabaseStatement("SELECT name FROM settings WHERE name = ?", {std::string(kMeta) + "scope"}));
    if (!info.Ok() || info.RowCount() != 1) {
        error = "this is not a MikroBase backup";
        return false;
    }
    meta.scope = GetMeta(archive, "scope");
    meta.ownerId = std::strtoll(GetMeta(archive, "owner_id").c_str(), nullptr, 10);
    meta.ownerName = GetMeta(archive, "owner_name");
    meta.createdBy = GetMeta(archive, "created_by");
    meta.createdAt = std::strtoll(GetMeta(archive, "created_at").c_str(), nullptr, 10);
    meta.schemaVersion = std::strtoll(GetMeta(archive, "schema_version").c_str(), nullptr, 10);
    if (meta.schemaVersion > CurrentSchemaVersion()) {
        error = "this backup was made by a newer MikroBase (schema " + std::to_string(meta.schemaVersion) + "); update MikroBase first";
        return false;
    }
    SchemaMigrator migrator(archive);         // an older backup gets the columns that were added since
    if (!migrator.Migrate(error))
        return false;
    archive.Execute(DatabaseStatement("DELETE FROM settings WHERE name LIKE ?", {std::string(kMeta) + "%"}));
    return true;
}

bool BackupArchive::RestoreOwner(Database &live, Database &archive, int64_t ownerId, const std::string &workFolder, std::string &error)
{
    if (!OwnerExists(live, ownerId)) {
        error = "this owner does not exist any more";
        return false;
    }
    if (!OwnerExists(archive, ownerId)) {
        error = "this backup has no data of your panel";
        return false;
    }
    // the safety copy of the current data
    const std::string safety = workFolder + "/safety-owner-" + std::to_string(ownerId) + ".mbk";
    BackupMeta safetyMeta;
    if (!BackupArchive::Create(live, ownerId, safetyMeta, safety, error)) {
        error = "cannot make the safety copy: " + error;
        return false;
    }

    auto replace = [&](Database &from, std::string &why) {
        return DatabaseCopier::Clear(live, why, ownerId) && RestoreOwnerRow(live, from, ownerId, why) &&
               DatabaseCopier::Copy(from, live, why, ownerId, false);
    };
    if (replace(archive, error)) {
        std::remove(safety.c_str());
        return true;
    }
    // something failed: put the old data back
    std::string undoError;
    Database old;
    BackupMeta oldMeta;
    if (BackupArchive::Open(safety, old, oldMeta, undoError) && replace(old, undoError)) {
        old.Close();
        std::remove(safety.c_str());
        error += " (your previous data was put back)";
    } else {
        error += " (the previous data could not be put back automatically: " + undoError + "; a copy is in " + safety + ")";
    }
    return false;
}

bool BackupArchive::RestoreFull(Database &live, Database &archive, const std::string &workFolder, std::string &error)
{
    const std::string safety = workFolder + "/safety-full.mbk";
    BackupMeta safetyMeta;
    if (!BackupArchive::Create(live, 0, safetyMeta, safety, error)) {
        error = "cannot make the safety copy: " + error;
        return false;
    }
    auto replace = [&](Database &from, std::string &why) {
        return DatabaseCopier::Clear(live, why, 0) && DatabaseCopier::Copy(from, live, why, 0, false);
    };
    if (replace(archive, error)) {
        std::remove(safety.c_str());
        return true;
    }
    std::string undoError;
    Database old;
    BackupMeta oldMeta;
    if (BackupArchive::Open(safety, old, oldMeta, undoError) && replace(old, undoError)) {
        old.Close();
        std::remove(safety.c_str());
        error += " (the previous data was put back)";
    } else {
        error += " (the previous data could not be put back automatically: " + undoError + "; a copy is in " + safety + ")";
    }
    return false;
}

} // namespace mikrobase
