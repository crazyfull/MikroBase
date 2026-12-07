#include "DatabaseCopier.h"

#include <vector>

#include "DatabaseTables.h"

namespace mikrobase {

namespace {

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
    for (const DatabaseTable &table : DatabaseTables()) {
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

bool DatabaseCopier::Copy(Database &source, Database &target, std::string &error, int64_t ownerId, bool includeOwnerRow)
{
    for (const DatabaseTable &table : DatabaseTables()) {
        if (ownerId > 0 && (!table.ownerFilter || (!includeOwnerRow && std::string(table.name) == "owners")))
            continue;                       // one owner only: just the rows that belong to it
        const std::string where = ownerId > 0 ? std::string(" AND (") + table.ownerFilter + ")" : std::string();
        const std::string columns = Join(table.columns, ", ");
        std::string marks;
        for (size_t i = 0; i < table.columns.size(); ++i)
            marks += (i ? ", " : "") + std::string("?");
        const std::string insert = std::string("INSERT INTO ") + table.name + "(" + columns + ") VALUES(" + marks + ")";

        int64_t lastId = 0;
        bool more = true;
        while (more) {
            DatabaseResult rows = table.hasId
                ? source.Execute(DatabaseStatement("SELECT " + columns + " FROM " + table.name + " WHERE id > ?" + where +
                                                   " ORDER BY id LIMIT " + std::to_string(kBatchRows),
                                                   ownerId > 0 ? std::vector<DatabaseValue>{lastId, ownerId} : std::vector<DatabaseValue>{lastId}))
                : source.Execute(DatabaseStatement("SELECT " + columns + " FROM " + table.name +
                                                   (ownerId > 0 ? std::string(" WHERE ") + table.ownerFilter : std::string()),
                                                   ownerId > 0 ? std::vector<DatabaseValue>{ownerId} : std::vector<DatabaseValue>{}));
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

bool DatabaseCopier::Clear(Database &target, std::string &error, int64_t ownerId)
{
    // children before parents; the settings of the cloud (credentials) are never touched
    const auto &tables = DatabaseTables();
    for (auto it = tables.rbegin(); it != tables.rend(); ++it) {
        const DatabaseTable &table = *it;
        if (ownerId > 0 && (!table.ownerFilter || std::string(table.name) == "owners"))
            continue;
        std::string sql = std::string("DELETE FROM ") + table.name;
        std::vector<DatabaseValue> params;
        if (ownerId > 0) {
            sql += std::string(" WHERE ") + table.ownerFilter;
            params.emplace_back(ownerId);
        } else if (std::string(table.name) == "settings") {
            sql += " WHERE name NOT LIKE 'cloud.%'";
        }
        DatabaseResult result = target.Execute(DatabaseStatement(sql, std::move(params)));
        if (!result.Ok()) {
            error = std::string("cannot clear ") + table.name + ": " + result.Error();
            return false;
        }
    }
    return true;
}

} // namespace mikrobase
