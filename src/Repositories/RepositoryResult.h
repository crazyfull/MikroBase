#ifndef MIKROBASE_REPOSITORYRESULT_H
#define MIKROBASE_REPOSITORYRESULT_H

#include <functional>
#include <string>
#include <utility>

namespace mikrobase {

// What every repository call hands to its callback: ok + value, or !ok + error.
template <typename T>
struct RepositoryResult
{
    bool ok = true;
    std::string error;
    T value{};

    static RepositoryResult Success(T result)
    {
        RepositoryResult r;
        r.value = std::move(result);
        return r;
    }

    static RepositoryResult Failure(std::string message)
    {
        RepositoryResult r;
        r.ok = false;
        r.error = std::move(message);
        return r;
    }
};

// Called on a database worker thread (see DatabaseCallback).
template <typename T>
using RepositoryCallback = std::function<void(RepositoryResult<T> &&)>;

} // namespace mikrobase

#endif // MIKROBASE_REPOSITORYRESULT_H
