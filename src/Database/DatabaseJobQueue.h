#ifndef MIKROBASE_DATABASEJOBQUEUE_H
#define MIKROBASE_DATABASEJOBQUEUE_H

#include <condition_variable>
#include <deque>
#include <mutex>

#include "DatabaseJob.h"

namespace mikrobase {

// Thread-safe FIFO between the code that submits SQL and the worker threads.
class DatabaseJobQueue
{
public:
    explicit DatabaseJobQueue(size_t maxJobs) : m_maxJobs(maxJobs) {}

    // False when the queue is closed or full (the job is not taken then).
    bool Push(DatabaseJob &&job);

    // Blocks until a job is available. False when the queue is closed and empty: the worker must exit.
    bool Pop(DatabaseJob &job);

    // No new jobs are accepted; the workers finish what is queued and then Pop() returns false.
    void Close();

    size_t Size() const;

private:
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<DatabaseJob> m_jobs;
    size_t m_maxJobs;
    bool m_closed = false;
};

} // namespace mikrobase

#endif // MIKROBASE_DATABASEJOBQUEUE_H
