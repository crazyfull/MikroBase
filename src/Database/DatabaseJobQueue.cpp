#include "DatabaseJobQueue.h"

namespace mikrobase {

bool DatabaseJobQueue::Push(DatabaseJob &&job)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_closed || m_jobs.size() >= m_maxJobs)
            return false;
        m_jobs.push_back(std::move(job));
    }
    m_wake.notify_one();
    return true;
}

bool DatabaseJobQueue::Pop(DatabaseJob &job)
{
    std::unique_lock<std::mutex> lock(m_mutex);
    m_wake.wait(lock, [this] { return m_closed || !m_jobs.empty(); });
    if (m_jobs.empty())
        return false;

    job = std::move(m_jobs.front());
    m_jobs.pop_front();
    return true;
}

void DatabaseJobQueue::Close()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_closed = true;
    }
    m_wake.notify_all();
}

size_t DatabaseJobQueue::Size() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_jobs.size();
}

} // namespace mikrobase
