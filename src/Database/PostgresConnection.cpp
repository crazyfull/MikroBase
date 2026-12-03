#include "PostgresConnection.h"

#include <cstdlib>

#include <libpq-fe.h>

namespace mikrobase {

// Type OIDs of pg_type (stable since PostgreSQL 7)
static const unsigned int OidBool = 16;
static const unsigned int OidInt8 = 20;
static const unsigned int OidInt2 = 21;
static const unsigned int OidInt4 = 23;
static const unsigned int OidFloat4 = 700;
static const unsigned int OidFloat8 = 701;
static const unsigned int OidNumeric = 1700;

static const size_t MaxCachedSql = 512;

PostgresConnection::PostgresConnection(const DatabaseConfig &config)
    : m_config(config)
{
}

PostgresConnection::~PostgresConnection()
{
    Close();
}

bool PostgresConnection::Open(std::string &error)
{
    m_conn = PQconnectdb(m_config.postgresConnectionString.c_str());
    if (!m_conn || PQstatus(m_conn) != CONNECTION_OK) {
        error = std::string("postgres connect failed: ") + (m_conn ? PQerrorMessage(m_conn) : "out of memory");
        Close();
        return false;
    }
    return true;
}

void PostgresConnection::Close()
{
    if (m_conn) {
        PQfinish(m_conn);
        m_conn = nullptr;
    }
}

bool PostgresConnection::EnsureConnected(std::string &error)
{
    if (!m_conn) {
        error = "postgres connection is closed";
        return false;
    }
    if (PQstatus(m_conn) == CONNECTION_OK)
        return true;

    PQreset(m_conn);
    if (PQstatus(m_conn) != CONNECTION_OK) {
        error = std::string("postgres reconnect failed: ") + PQerrorMessage(m_conn);
        return false;
    }
    return true;
}

std::string PostgresConnection::ConvertPlaceholders(const std::string &sql)
{
    std::string converted;
    converted.reserve(sql.size() + 8);

    char quote = 0;
    int index = 0;
    for (char c : sql) {
        if (quote) {
            if (c == quote)
                quote = 0;
            converted += c;
        } else if (c == '\'' || c == '"') {
            quote = c;
            converted += c;
        } else if (c == '?') {
            converted += '$';
            converted += std::to_string(++index);
        } else {
            converted += c;
        }
    }
    return converted;
}

const std::string &PostgresConnection::CachedSql(const std::string &sql)
{
    auto found = m_sqlCache.find(sql);
    if (found != m_sqlCache.end())
        return found->second;

    if (m_sqlCache.size() >= MaxCachedSql)
        m_sqlCache.clear();
    return m_sqlCache.emplace(sql, ConvertPlaceholders(sql)).first->second;
}

static DatabaseValue ConvertCell(const char *text, unsigned int oid)
{
    switch (oid) {
    case OidInt2:
    case OidInt4:
    case OidInt8:
        return DatabaseValue(static_cast<int64_t>(std::strtoll(text, nullptr, 10)));
    case OidBool:
        return DatabaseValue(static_cast<int64_t>(text[0] == 't' ? 1 : 0));
    case OidFloat4:
    case OidFloat8:
    case OidNumeric:
        return DatabaseValue(std::strtod(text, nullptr));
    default:
        return DatabaseValue(std::string(text));
    }
}

DatabaseResult PostgresConnection::Execute(const DatabaseStatement &statement)
{
    std::string error;
    if (!EnsureConnected(error))
        return DatabaseResult::Failure(error);

    PGresult *raw;
    if (statement.isScript) {
        raw = PQexec(m_conn, statement.sql.c_str()); // simple protocol: several statements are allowed
    } else {
        const std::string &sql = CachedSql(statement.sql);

        std::vector<std::string> texts(statement.params.size());
        std::vector<const char *> values(statement.params.size(), nullptr);
        for (size_t i = 0; i < statement.params.size(); ++i) {
            if (statement.params[i].IsNull())
                continue;
            texts[i] = statement.params[i].AsString();
            values[i] = texts[i].c_str();
        }
        raw = PQexecParams(m_conn, sql.c_str(), static_cast<int>(values.size()), nullptr,
                           values.empty() ? nullptr : values.data(), nullptr, nullptr, 0);
    }

    if (!raw)
        return DatabaseResult::Failure(std::string("postgres: ") + PQerrorMessage(m_conn));

    DatabaseResult result;
    const ExecStatusType status = PQresultStatus(raw);
    if (status == PGRES_TUPLES_OK) {
        const int columnCount = PQnfields(raw);
        const int rowCount = PQntuples(raw);

        std::vector<std::string> columns;
        columns.reserve(static_cast<size_t>(columnCount));
        for (int c = 0; c < columnCount; ++c)
            columns.emplace_back(PQfname(raw, c));
        result.SetColumns(std::move(columns));

        for (int r = 0; r < rowCount; ++r) {
            DatabaseResult::Row row;
            row.reserve(static_cast<size_t>(columnCount));
            for (int c = 0; c < columnCount; ++c) {
                if (PQgetisnull(raw, r, c))
                    row.emplace_back();
                else
                    row.push_back(ConvertCell(PQgetvalue(raw, r, c), PQftype(raw, c)));
            }
            result.AddRow(std::move(row));
        }
        result.SetAffectedRows(rowCount);
    } else if (status == PGRES_COMMAND_OK) {
        result.SetAffectedRows(std::strtoll(PQcmdTuples(raw), nullptr, 10));
    } else {
        result.SetError(PQresultErrorMessage(raw));
    }

    PQclear(raw);
    return result;
}

} // namespace mikrobase
