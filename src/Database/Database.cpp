#include "Database.h"

#include <future>

namespace mikrobase {

bool Database::Open(const DatabaseConfig &config, std::string &error)
{
    if (m_pool) {
        error = "database is already open";
        return false;
    }

    auto pool = std::make_unique<DatabaseWorkerPool>(config);
    if (!pool->Start(error))
        return false;

    m_type = config.type;
    m_pool = std::move(pool);
    return true;
}

void Database::Close()
{
    if (m_pool) {
        m_pool->Stop();
        m_pool.reset();
    }
}

bool Database::ExecuteAsync(DatabaseStatement statement, DatabaseCallback callback)
{
    return m_pool && m_pool->Submit(std::move(statement), std::move(callback));
}

bool Database::ExecuteTransactionAsync(std::vector<DatabaseStatement> statements, DatabaseCallback callback)
{
    return m_pool && m_pool->SubmitTransaction(std::move(statements), std::move(callback));
}

DatabaseResult Database::Execute(DatabaseStatement statement)
{
    auto promise = std::make_shared<std::promise<DatabaseResult>>();
    std::future<DatabaseResult> future = promise->get_future();

    const bool queued = ExecuteAsync(std::move(statement),
                                     [promise](DatabaseResult &&result) { promise->set_value(std::move(result)); });
    if (!queued)
        return DatabaseResult::Failure("database is closed or its queue is full");
    return future.get();
}

DatabaseResult Database::ExecuteTransaction(std::vector<DatabaseStatement> statements)
{
    auto promise = std::make_shared<std::promise<DatabaseResult>>();
    std::future<DatabaseResult> future = promise->get_future();

    const bool queued = ExecuteTransactionAsync(std::move(statements),
                                                [promise](DatabaseResult &&result) { promise->set_value(std::move(result)); });
    if (!queued)
        return DatabaseResult::Failure("database is closed or its queue is full");
    return future.get();
}

} // namespace mikrobase
