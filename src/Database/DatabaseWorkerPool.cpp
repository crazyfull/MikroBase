#include "DatabaseWorkerPool.h"

#include <condition_variable>
#include <cstdio>
#include <mutex>

#include "DatabaseConnectionFactory.h"

namespace mikrobase {

// Shared between Start() and the workers while they open their connections.
struct StartupState
{
    std::mutex mutex;
    std::mutex openMutex; // connections are opened one at a time: switching a new file to WAL needs an exclusive lock
    std::condition_variable done;
    size_t pending = 0;
    std::string firstError;
};

DatabaseWorkerPool::DatabaseWorkerPool(DatabaseConfig config)
    : m_config(std::move(config))
{
    m_config.ApplyDefaults();
}

DatabaseWorkerPool::~DatabaseWorkerPool()
{
    Stop();
}

bool DatabaseWorkerPool::Start(std::string &error)
{
    if (m_running) {
        error = "database pool already started";
        return false;
    }

    m_writerQueue = std::make_unique<DatabaseJobQueue>(m_config.maxQueuedJobs);
    m_readerQueue = std::make_unique<DatabaseJobQueue>(m_config.maxQueuedJobs);

    StartupState startup;
    startup.pending = m_config.writerWorkers + m_config.readerWorkers;

    for (unsigned i = 0; i < m_config.writerWorkers; ++i)
        m_threads.emplace_back(&DatabaseWorkerPool::WorkerMain, this, false, m_writerQueue.get(), &startup);
    for (unsigned i = 0; i < m_config.readerWorkers; ++i)
        m_threads.emplace_back(&DatabaseWorkerPool::WorkerMain, this, true, m_readerQueue.get(), &startup);

    {
        std::unique_lock<std::mutex> lock(startup.mutex);
        startup.done.wait(lock, [&startup] { return startup.pending == 0; });
        error = startup.firstError;
    }

    m_running = error.empty();
    if (!m_running)
        Stop(); // a worker could not connect: the others exit when their queue is closed
    return m_running;
}

void DatabaseWorkerPool::Stop()
{
    if (m_writerQueue)
        m_writerQueue->Close();
    if (m_readerQueue)
        m_readerQueue->Close();

    for (std::thread &thread : m_threads) {
        if (thread.joinable())
            thread.join();
    }
    m_threads.clear();
    m_running = false;
}

void DatabaseWorkerPool::WorkerMain(bool readerOnly, DatabaseJobQueue *queue, StartupState *startup)
{
    std::unique_ptr<DatabaseConnection> connection = DatabaseConnectionFactory::Create(m_config, readerOnly);

    std::string error;
    bool opened;
    {
        std::lock_guard<std::mutex> openLock(startup->openMutex);
        opened = connection->Open(error);
    }
    {
        std::lock_guard<std::mutex> lock(startup->mutex);
        if (!opened && startup->firstError.empty())
            startup->firstError = error;
        --startup->pending;
        // notified under the lock: Start() may destroy "startup" as soon as it sees pending == 0
        startup->done.notify_all();
    }

    if (!opened)
        return;

    DatabaseJob job;
    while (queue->Pop(job)) {
        DatabaseResult result;
        if (job.transaction)
            result = connection->ExecuteTransaction(job.statements);
        else if (!job.statements.empty())
            result = connection->Execute(job.statements.front());
        else
            result = DatabaseResult::Failure("empty database job");

        if (job.callback) {
            try {
                job.callback(std::move(result));
            } catch (const std::exception &e) {
                std::fprintf(stderr, "database callback threw: %s\n", e.what());
            } catch (...) {
                std::fprintf(stderr, "database callback threw an unknown exception\n");
            }
        }
        job = DatabaseJob();
    }
}

bool DatabaseWorkerPool::Submit(DatabaseStatement statement, DatabaseCallback callback)
{
    if (!m_running)
        return false;

    DatabaseJobQueue *queue = (m_config.readerWorkers > 0 && statement.IsReadOnly()) ? m_readerQueue.get()
                                                                                       : m_writerQueue.get();
    DatabaseJob job;
    job.statements.push_back(std::move(statement));
    job.callback = std::move(callback);
    return queue->Push(std::move(job));
}

bool DatabaseWorkerPool::SubmitTransaction(std::vector<DatabaseStatement> statements, DatabaseCallback callback)
{
    if (!m_running)
        return false;

    DatabaseJob job;
    job.statements = std::move(statements);
    job.transaction = true;
    job.callback = std::move(callback);
    return m_writerQueue->Push(std::move(job));
}

size_t DatabaseWorkerPool::PendingJobs() const
{
    if (!m_running)
        return 0;
    return m_writerQueue->Size() + m_readerQueue->Size();
}

} // namespace mikrobase
