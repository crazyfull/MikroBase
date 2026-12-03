#include "BuildInfo.h"

#include <sqlite3.h>
#include <libpq-fe.h>

namespace mikrobase {

std::string BuildInfo::AppVersion()
{
    return std::to_string(MIKROBASE_VERSION_MAJOR) + "." +
           std::to_string(MIKROBASE_VERSION_MINOR) + "." +
           std::to_string(MIKROBASE_VERSION_PATCH);
}

std::string BuildInfo::SqliteVersion()
{
    return sqlite3_libversion();
}

std::string BuildInfo::PostgresClientVersion()
{
    // PQlibVersion() returns major * 10000 + minor (PostgreSQL 10 and newer).
    const int version = PQlibVersion();
    return std::to_string(version / 10000) + "." + std::to_string(version % 10000);
}

std::string BuildInfo::Describe()
{
    return "MikroBase " + AppVersion() +
           " (sqlite " + SqliteVersion() +
           ", libpq " + PostgresClientVersion() + ")";
}

} // namespace mikrobase
