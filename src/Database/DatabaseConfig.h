#ifndef MIKROBASE_DATABASECONFIG_H
#define MIKROBASE_DATABASECONFIG_H

#include <cstddef>
#include <string>

#include "DatabaseType.h"

namespace mikrobase {

struct DatabaseConfig
{
    DatabaseType type = DatabaseType::Sqlite;

    // SQLite: file path, or a "file:name?mode=memory&cache=shared" URI.
    std::string sqlitePath = "mikrobase.db";
    unsigned sqliteBusyTimeoutMs = 5000;

    // PostgreSQL: libpq connection string. Use an IP address or a Unix socket directory as host
    // (the static binary cannot resolve host names through glibc).
    std::string postgresConnectionString = "host=127.0.0.1 port=5432 dbname=mikrobase user=mikrobase";

    // Workers that write (INSERT / UPDATE / DELETE / DDL / transactions) and workers that only
    // run SELECT. 0 = default: SQLite 1 writer + 2..4 readers, PostgreSQL 2..8 writers and no readers
    // (with no reader workers every statement goes through the writer workers).
    unsigned writerWorkers = 0;
    unsigned readerWorkers = 0;

    // Jobs that may wait in the queues; Submit() fails when a queue is full.
    size_t maxQueuedJobs = 100000;

    // Fills in the 0 values above with the defaults for the type and the number of CPUs.
    void ApplyDefaults();
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASECONFIG_H
