#include "DatabaseCopier.h"

#include <vector>

namespace mikrobase {

namespace {

struct Table
{
    const char *name;
    std::vector<std::string> columns;   // the first one is "id" (integer key) except for settings
    bool hasId;
};

// parents before children
const std::vector<Table> &Tables()
{
    static const std::vector<Table> tables = {
        {"owners", {"id", "username", "password_hash", "name", "enable", "is_main", "default_password", "created_at",
                    "panel_host", "panel_path", "portal_host", "portal_path", "clean_days"}, true},
        {"member_traffic", {"id", "owner_id", "period_start", "period_end", "download_bytes", "upload_bytes"}, true},
        {"profiles", {"id", "owner_id", "name", "name_for_users", "validity_seconds", "start_with", "download_limit",
                      "upload_limit", "total_limit", "rate_limit"}, true},
        {"users", {"id", "owner_id", "username", "password", "shared_users", "enable", "description", "phone", "email", "telegram",
                  "total_download", "total_upload", "total_uptime", "created_at"}, true},
        {"routers", {"id", "owner_id", "name", "address", "secret", "coa_port", "coa_secret", "enable"}, true},
        {"user_profiles", {"id", "user_id", "profile_id", "status", "assigned_at", "started_at", "expires_at", "ended_at",
                           "download_remaining", "upload_remaining", "total_remaining"}, true},
        {"router_stats", {"router_id", "auth_requests", "auth_accepts", "auth_rejects", "acct_requests", "bad_requests", "reset_at"}, false},
        {"sessions", {"id", "owner_id", "user_id", "router_id", "username", "acct_session_id", "framed_ip",
                      "calling_station_id", "started_at", "last_update", "ended_at", "download_bytes", "upload_bytes",
                      "terminate_cause", "active"}, true},
        {"settings", {"name", "value"}, false},
    };
    return tables;
}

std::string Join(const std::vector<std::string> &items, const std::string &separator)
{
    std::string text;
    for (size_t i = 0; i < items.size(); ++i)
        text += (i ? separator : std::string()) + items[i];
    return text;
}

constexpr int64_t kBatchRows = 500;

} // namespace

bool DatabaseCopier::IsEmpty(Database &target, std::string &error)
{
    for (const Table &table : Tables()) {
        DatabaseResult result = target.Execute(DatabaseStatement(std::string("SELECT COUNT(*) AS n FROM ") + table.name));
        if (!result.Ok()) {
            error = std::string("cannot read ") + table.name + ": " + result.Error();
            return false;
        }
        if (result.RowCount() == 1 && result.At(0, "n").AsInt64() != 0) {
            error = std::string("the target database is not empty (table ") + table.name + " has rows)";
            return false;
        }
    }
    return true;
}

bool DatabaseCopier::Copy(Database &source, Database &target, std::string &error)
{
    for (const Table &table : Tables()) {
        const std::string columns = Join(table.columns, ", ");
        std::string marks;
        for (size_t i = 0; i < table.columns.size(); ++i)
            marks += (i ? ", " : "") + std::string("?");
        const std::string insert = std::string("INSERT INTO ") + table.name + "(" + columns + ") VALUES(" + marks + ")";

        int64_t lastId = 0;
        bool more = true;
        while (more) {
            DatabaseResult rows = table.hasId
                ? source.Execute(DatabaseStatement("SELECT " + columns + " FROM " + table.name + " WHERE id > ? ORDER BY id LIMIT " +
                                                   std::to_string(kBatchRows), {lastId}))
                : source.Execute(DatabaseStatement("SELECT " + columns + " FROM " + table.name));
            if (!rows.Ok()) {
                error = std::string("cannot read ") + table.name + ": " + rows.Error();
                return false;
            }
            std::vector<DatabaseStatement> statements;
            for (size_t row = 0; row < rows.RowCount(); ++row) {
                std::vector<DatabaseValue> values;
                for (size_t column = 0; column < table.columns.size(); ++column)
                    values.push_back(rows.At(row, column));
                statements.emplace_back(insert, std::move(values));
            }
            if (!statements.empty()) {
                DatabaseResult written = target.ExecuteTransaction(std::move(statements));
                if (!written.Ok()) {
                    error = std::string("cannot write ") + table.name + ": " + written.Error();
                    return false;
                }
                if (table.hasId)
                    lastId = rows.At(rows.RowCount() - 1, 0).AsInt64();
            }
            more = table.hasId && static_cast<int64_t>(rows.RowCount()) == kBatchRows;
        }

        if (table.hasId && target.Type() == DatabaseType::Postgres) {
            // the next INSERT without an id must continue after the copied ones
            DatabaseResult sequence = target.Execute(DatabaseStatement(
                std::string("SELECT setval(pg_get_serial_sequence('") + table.name + "', 'id'), COALESCE(MAX(id), 1), MAX(id) IS NOT NULL) FROM " + table.name));
            if (!sequence.Ok()) {
                error = std::string("cannot move the id sequence of ") + table.name + ": " + sequence.Error();
                return false;
            }
        }
    }
    return true;
}

} // namespace mikrobase
