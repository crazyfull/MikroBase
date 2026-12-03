#ifndef MIKROBASE_DATABASEWORKERPOOL_H
#define MIKROBASE_DATABASEWORKERPOOL_H

#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "DatabaseConfig.h"
#include "DatabaseJob.h"
#include "DatabaseJobQueue.h"

namespace mikrobase {

struct StartupState;

// A fixed set of worker threads, each with its own connection, always ready. A statement added to a
// queue is executed as soon as a worker is free and the result goes to the callback.
//
//   writer queue -> writer workers : everything that is not a plain SELECT, scripts, transactions
//   reader queue -> reader workers : SELECT (only when the config has reader workers)
//
// Jobs of one queue start in the order they were submitted; with several workers on a queue they can finish
// in a different order.
class DatabaseWorkerPool
{
public:
    explicit DatabaseWorkerPool(DatabaseConfig config);
    ~DatabaseWorkerPool();

    DatabaseWorkerPool(const DatabaseWorkerPool &) = delete;
    DatabaseWorkerPool &operator=(const DatabaseWorkerPool &) = delete;

    // Starts the threads and waits until every worker has opened its connection.
    bool Start(std::string &error);

    // Stops accepting jobs, runs everything already queued, then joins the threads.
    void Stop();

    // False when the pool is stopped or the queue is full; then the callback is NOT called.
    bool Submit(DatabaseStatement statement, DatabaseCallback callback);
    bool SubmitTransaction(std::vector<DatabaseStatement> statements, DatabaseCallback callback);

    size_t PendingJobs() const;
    const DatabaseConfig &Config() const { return m_config; }

private:
    void WorkerMain(bool readerOnly, DatabaseJobQueue *queue, StartupState *startup);

    DatabaseConfig m_config;
    std::unique_ptr<DatabaseJobQueue> m_writerQueue;
    std::unique_ptr<DatabaseJobQueue> m_readerQueue;
    std::vector<std::thread> m_threads;
    bool m_running = false;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASEWORKERPOOL_H
