#include "RouterCache.h"

#include <mutex>

namespace mikrobase {

void RouterCache::Replace(const std::vector<Router> &routers)
{
    std::unordered_map<std::string, std::shared_ptr<const Router>> fresh;
    for (const Router &router : routers) {
        if (router.enable)
            fresh[router.address] = std::make_shared<const Router>(router);
    }

    std::unique_lock<std::shared_mutex> lock(m_mutex);
    m_byAddress.swap(fresh);
}

std::shared_ptr<const Router> RouterCache::Find(const std::string &sourceIp) const
{
    std::shared_lock<std::shared_mutex> lock(m_mutex);

    auto exact = m_byAddress.find(sourceIp);
    if (exact != m_byAddress.end())
        return exact->second;

    auto any = m_byAddress.find(Router::AnyAddress);
    return any != m_byAddress.end() ? any->second : nullptr;
}

std::shared_ptr<const Router> RouterCache::FindById(int64_t id) const
{
    std::shared_lock<std::shared_mutex> lock(m_mutex);
    for (const auto &entry : m_byAddress) {
        if (entry.second->id == id)
            return entry.second;
    }
    return nullptr;
}

std::vector<std::shared_ptr<const Router>> RouterCache::All() const
{
    std::shared_lock<std::shared_mutex> lock(m_mutex);
    std::vector<std::shared_ptr<const Router>> list;
    list.reserve(m_byAddress.size());
    for (const auto &entry : m_byAddress)
        list.push_back(entry.second);
    return list;
}

size_t RouterCache::Size() const
{
    std::shared_lock<std::shared_mutex> lock(m_mutex);
    return m_byAddress.size();
}

} // namespace mikrobase
