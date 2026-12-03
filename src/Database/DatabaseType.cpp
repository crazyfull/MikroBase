#include "DatabaseType.h"

#include <algorithm>
#include <cctype>

namespace mikrobase {

const char *DatabaseTypeName(DatabaseType type)
{
    return type == DatabaseType::Postgres ? "postgres" : "sqlite";
}

bool ParseDatabaseType(const std::string &text, DatabaseType &type)
{
    std::string lower = text;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "sqlite" || lower == "sqlite3") {
        type = DatabaseType::Sqlite;
        return true;
    }
    if (lower == "postgres" || lower == "postgresql" || lower == "pg") {
        type = DatabaseType::Postgres;
        return true;
    }
    return false;
}

} // namespace mikrobase
