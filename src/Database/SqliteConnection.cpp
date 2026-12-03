#include "SqliteConnection.h"

#include <sqlite3.h>

namespace mikrobase {

static const size_t MaxCachedStatements = 256;

SqliteConnection::SqliteConnection(const DatabaseConfig &config, bool readerOnly)
    : m_config(config), m_readerOnly(readerOnly)
{
}

SqliteConnection::~SqliteConnection()
{
    Close();
}

bool SqliteConnection::Open(std::string &error)
{
    // One connection per worker thread: no SQLite mutex needed (NOMUTEX).
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX | SQLITE_OPEN_URI;
    const int rc = sqlite3_open_v2(m_config.sqlitePath.c_str(), &m_db, flags, nullptr);
    if (rc != SQLITE_OK) {
        error = std::string("sqlite open failed: ") + (m_db ? sqlite3_errmsg(m_db) : sqlite3_errstr(rc));
        Close();
        return false;
    }

    sqlite3_busy_timeout(m_db, static_cast<int>(m_config.sqliteBusyTimeoutMs));

    std::string pragmas = "PRAGMA journal_mode=WAL;"
                          "PRAGMA synchronous=NORMAL;"
                          "PRAGMA foreign_keys=ON;"
                          "PRAGMA temp_store=MEMORY;";
    if (m_readerOnly)
        pragmas += "PRAGMA query_only=ON;";

    char *message = nullptr;
    if (sqlite3_exec(m_db, pragmas.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
        error = std::string("sqlite pragma failed: ") + (message ? message : "unknown error");
        sqlite3_free(message);
        Close();
        return false;
    }
    return true;
}

void SqliteConnection::Close()
{
    ClearStatementCache();
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

void SqliteConnection::ClearStatementCache()
{
    for (auto &entry : m_statementCache)
        sqlite3_finalize(entry.second);
    m_statementCache.clear();
}

sqlite3_stmt *SqliteConnection::GetStatement(const std::string &sql, std::string &error)
{
    auto found = m_statementCache.find(sql);
    if (found != m_statementCache.end())
        return found->second;

    sqlite3_stmt *statement = nullptr;
    if (sqlite3_prepare_v2(m_db, sql.c_str(), static_cast<int>(sql.size()), &statement, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(m_db);
        return nullptr;
    }
    if (!statement) {
        error = "empty SQL statement";
        return nullptr;
    }

    if (m_statementCache.size() >= MaxCachedStatements)
        ClearStatementCache();
    m_statementCache.emplace(sql, statement);
    return statement;
}

DatabaseResult SqliteConnection::ExecuteScript(const std::string &sql)
{
    char *message = nullptr;
    if (sqlite3_exec(m_db, sql.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
        DatabaseResult failure = DatabaseResult::Failure(message ? message : "sqlite script failed");
        sqlite3_free(message);
        return failure;
    }
    // A script can change the schema: the cached statements must be prepared again.
    ClearStatementCache();
    return DatabaseResult();
}

DatabaseResult SqliteConnection::Execute(const DatabaseStatement &statement)
{
    if (!m_db)
        return DatabaseResult::Failure("sqlite connection is closed");
    if (statement.isScript)
        return ExecuteScript(statement.sql);

    std::string error;
    sqlite3_stmt *stmt = GetStatement(statement.sql, error);
    if (!stmt)
        return DatabaseResult::Failure(error);

    if (static_cast<int>(statement.params.size()) != sqlite3_bind_parameter_count(stmt))
        return DatabaseResult::Failure("sqlite: wrong number of parameters (expected " +
                                       std::to_string(sqlite3_bind_parameter_count(stmt)) + ", got " +
                                       std::to_string(statement.params.size()) + ")");

    for (size_t i = 0; i < statement.params.size(); ++i) {
        const DatabaseValue &value = statement.params[i];
        const int index = static_cast<int>(i) + 1;
        int rc = SQLITE_OK;
        switch (value.GetKind()) {
        case DatabaseValue::Kind::Null:
            rc = sqlite3_bind_null(stmt, index);
            break;
        case DatabaseValue::Kind::Integer:
            rc = sqlite3_bind_int64(stmt, index, value.AsInt64());
            break;
        case DatabaseValue::Kind::Real:
            rc = sqlite3_bind_double(stmt, index, value.AsDouble());
            break;
        case DatabaseValue::Kind::Text: {
            const std::string text = value.AsString();
            rc = sqlite3_bind_text(stmt, index, text.data(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
            break;
        }
        }
        if (rc != SQLITE_OK) {
            const std::string message = sqlite3_errmsg(m_db);
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
            return DatabaseResult::Failure("sqlite bind failed: " + message);
        }
    }

    DatabaseResult result;
    const int columnCount = sqlite3_column_count(stmt);
    if (columnCount > 0) {
        std::vector<std::string> columns;
        columns.reserve(static_cast<size_t>(columnCount));
        for (int i = 0; i < columnCount; ++i)
            columns.emplace_back(sqlite3_column_name(stmt, i));
        result.SetColumns(std::move(columns));
    }

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        DatabaseResult::Row row;
        row.reserve(static_cast<size_t>(columnCount));
        for (int i = 0; i < columnCount; ++i) {
            switch (sqlite3_column_type(stmt, i)) {
            case SQLITE_INTEGER:
                row.emplace_back(static_cast<int64_t>(sqlite3_column_int64(stmt, i)));
                break;
            case SQLITE_FLOAT:
                row.emplace_back(sqlite3_column_double(stmt, i));
                break;
            case SQLITE_NULL:
                row.emplace_back();
                break;
            default: { // TEXT and BLOB are returned as a string of bytes
                const char *text = reinterpret_cast<const char *>(sqlite3_column_blob(stmt, i));
                const int size = sqlite3_column_bytes(stmt, i);
                row.emplace_back(std::string(text ? text : "", static_cast<size_t>(size)));
                break;
            }
            }
        }
        result.AddRow(std::move(row));
    }

    if (rc != SQLITE_DONE) {
        const std::string message = sqlite3_errmsg(m_db);
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
        return DatabaseResult::Failure(message);
    }

    if (columnCount == 0) {
        result.SetAffectedRows(sqlite3_changes(m_db));
        result.SetLastInsertId(sqlite3_last_insert_rowid(m_db));
    }

    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    return result;
}

} // namespace mikrobase
