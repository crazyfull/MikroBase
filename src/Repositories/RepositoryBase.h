#ifndef MIKROBASE_REPOSITORYBASE_H
#define MIKROBASE_REPOSITORYBASE_H

#include <cstdint>
#include <ctime>
#include <functional>
#include <optional>
#include <vector>

#include "Database/Database.h"
#include "RepositoryResult.h"

namespace mikrobase {

// Helpers shared by the repositories: run one statement and turn the DatabaseResult into typed values.
// All repository methods are asynchronous: the callback runs on a database worker thread.
class RepositoryBase
{
protected:
    explicit RepositoryBase(Database &database) : m_database(database) {}

    static int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }

    template <typename T>
    using RowMapper = std::function<T(const DatabaseResult &, size_t)>;

    // Hands the statement to the database; reports "queue full / closed" through the callback too.
    void Run(DatabaseStatement statement, DatabaseCallback callback)
    {
        DatabaseCallback fallback = callback;
        if (!m_database.ExecuteAsync(std::move(statement), std::move(callback)) && fallback)
            fallback(DatabaseResult::Failure("database is closed or its queue is full"));
    }

    template <typename T>
    void QueryRows(DatabaseStatement statement, RowMapper<T> mapRow, RepositoryCallback<std::vector<T>> callback)
    {
        Run(std::move(statement), [mapRow, callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<std::vector<T>>::Failure(result.Error()));
                return;
            }
            std::vector<T> rows;
            rows.reserve(result.RowCount());
            for (size_t i = 0; i < result.RowCount(); ++i)
                rows.push_back(mapRow(result, i));
            callback(RepositoryResult<std::vector<T>>::Success(std::move(rows)));
        });
    }

    template <typename T>
    void QueryOne(DatabaseStatement statement, RowMapper<T> mapRow, RepositoryCallback<std::optional<T>> callback)
    {
        Run(std::move(statement), [mapRow, callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<std::optional<T>>::Failure(result.Error()));
                return;
            }
            if (result.RowCount() == 0)
                callback(RepositoryResult<std::optional<T>>::Success(std::nullopt));
            else
                callback(RepositoryResult<std::optional<T>>::Success(mapRow(result, 0)));
        });
    }

    // INSERT ... RETURNING id  ->  the new id (works on SQLite >= 3.35 and PostgreSQL).
    void InsertReturningId(DatabaseStatement statement, RepositoryCallback<int64_t> callback)
    {
        Run(std::move(statement), [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else if (result.RowCount() == 0)
                callback(RepositoryResult<int64_t>::Failure("insert returned no id"));
            else
                callback(RepositoryResult<int64_t>::Success(result.At(0, 0).AsInt64()));
        });
    }

    // UPDATE / DELETE  ->  number of rows changed.
    void ExecuteForCount(DatabaseStatement statement, RepositoryCallback<int64_t> callback)
    {
        Run(std::move(statement), [callback](DatabaseResult &&result) {
            if (!result.Ok())
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
            else
                callback(RepositoryResult<int64_t>::Success(result.AffectedRows()));
        });
    }

    Database &m_database;
};

} // namespace mikrobase

#endif // MIKROBASE_REPOSITORYBASE_H
