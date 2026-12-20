#include "ClientStats.h"

namespace mikrobase {

namespace {
// An authenticated user can still send anything: the numbers of different texts are bounded.
constexpr size_t kMaxKeys = 20000;

std::string Clean(const JsonValue &body, const char *key, bool lower)
{
    if (!body.Has(key) || !body.Get(key).IsString())
        return std::string();
    const std::string &raw = body.Get(key).AsString();
    std::string out;
    for (char c : raw) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f)
            continue;
        if (out.empty() && c == ' ')
            continue;
        out += (lower && c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (out.size() >= 48)
            break;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}
} // namespace

ClientInfo ClientStats::InfoFrom(const JsonValue &body)
{
    ClientInfo info;
    info.platform = Clean(body, "platform", true);
    info.osVersion = Clean(body, "osVersion", false);
    info.appVersion = Clean(body, "appVersion", false);
    info.coreVersion = Clean(body, "coreVersion", false);
    return info;
}

void ClientStats::Record(int64_t ownerId, int64_t now, const ClientInfo &info)
{
    const int64_t bucket = now / kClientStatsBucket * kClientStatsBucket;
    std::lock_guard<std::mutex> lock(m_mutex);
    Key key(bucket, ownerId, info);
    auto found = m_counts.find(key);
    if (found != m_counts.end())
        ++found->second;
    else if (m_counts.size() < kMaxKeys)
        m_counts.emplace(std::move(key), 1);
}

std::vector<ClientRow> ClientStats::Take()
{
    std::map<Key, int64_t> taken;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        taken.swap(m_counts);
    }
    std::vector<ClientRow> rows;
    rows.reserve(taken.size());
    for (const auto &entry : taken) {
        ClientRow row;
        row.bucket = std::get<0>(entry.first);
        row.ownerId = std::get<1>(entry.first);
        row.info = std::get<2>(entry.first);
        row.requests = entry.second;
        rows.push_back(std::move(row));
    }
    return rows;
}

} // namespace mikrobase
