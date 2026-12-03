#ifndef MIKROBASE_DATABASE_H
#define MIKROBASE_DATABASE_H

#include <memory>
#include <string>
#include <vector>

#include "DatabaseConfig.h"
#include "DatabaseJob.h"
#include "DatabaseResult.h"
#include "DatabaseStatement.h"
#include "DatabaseWorkerPool.h"

namespace mikrobase {

// The Database Abstraction Layer: the rest of MikroBase talks to this class only, so switching between
// SQLite and PostgreSQL is a configuration change. Every statement is queued and executed by a ready worker.
//
//   Database db;
//   db.Open(config, error);
//   db.ExecuteAsync(DatabaseStatement("SELECT id FROM users WHERE username = ?", {"ali"}),
//                   [](DatabaseResult &&result) { ... });            // runs on a worker thread
//   DatabaseResult result = db.Execute(DatabaseStatement("SELECT 1")); // blocks: startup code and tests
class Database
{
public:
    Database() = default;
    ~Database() { Close(); }

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool Open(const DatabaseConfig &config, std::string &error);

    // Runs the queued jobs, then closes every connection.
    void Close();

    bool IsOpen() const { return m_pool != nullptr; }
    DatabaseType Type() const { return m_type; }

    // Asynchronous. False when the pool is closed or the queue is full (the callback is not called then).
    bool ExecuteAsync(DatabaseStatement statement, DatabaseCallback callback);
    bool ExecuteTransactionAsync(std::vector<DatabaseStatement> statements, DatabaseCallback callback);

    // Blocking variants. Never call them from a database callback (the worker would wait for itself) or
    // from a netRector reactor thread that must stay responsive.
    DatabaseResult Execute(DatabaseStatement statement);
    DatabaseResult ExecuteTransaction(std::vector<DatabaseStatement> statements);

    size_t PendingJobs() const { return m_pool ? m_pool->PendingJobs() : 0; }

private:
    std::unique_ptr<DatabaseWorkerPool> m_pool;
    DatabaseType m_type = DatabaseType::Sqlite;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASE_H
