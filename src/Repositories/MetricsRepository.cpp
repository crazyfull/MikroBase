#include "MetricsRepository.h"

#include <cstdlib>
#include <memory>

namespace mikrobase {

namespace {

// Runs the statements one after the other; stops at the first failure.
void RunAll(Database &database, std::shared_ptr<std::vector<DatabaseStatement>> statements, RepositoryCallback<int64_t> callback)
{
    auto step = std::make_shared<std::function<void(size_t)>>();
    *step = [&database, statements, step, callback](size_t index) {
        if (index >= statements->size()) {
            callback(RepositoryResult<int64_t>::Success(static_cast<int64_t>(statements->size())));
            *step = nullptr;                        // break the reference cycle
            return;
        }
        DatabaseCallback next = [step, callback, index](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
                *step = nullptr;
                return;
            }
            (*step)(index + 1);
        };
        DatabaseCallback fallback = next;
        if (!database.ExecuteAsync((*statements)[index], std::move(next)))
            fallback(DatabaseResult::Failure("database is closed or its queue is full"));
    };
    (*step)(0);
}

} // namespace

namespace {
DatabaseStatement RadiusStatement(int64_t bucket, int64_t ownerId, const RadiusCounts &c)
{
    return DatabaseStatement(
        "INSERT INTO radius_stats (bucket, owner_id, auth_requests, auth_accepts, auth_rejects, acct_requests, bad_requests, "
        "download_bytes, upload_bytes) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(bucket, owner_id) DO UPDATE SET "
        "auth_requests = radius_stats.auth_requests + excluded.auth_requests, "
        "auth_accepts = radius_stats.auth_accepts + excluded.auth_accepts, "
        "auth_rejects = radius_stats.auth_rejects + excluded.auth_rejects, "
        "acct_requests = radius_stats.acct_requests + excluded.acct_requests, "
        "bad_requests = radius_stats.bad_requests + excluded.bad_requests, "
        "download_bytes = radius_stats.download_bytes + excluded.download_bytes, "
        "upload_bytes = radius_stats.upload_bytes + excluded.upload_bytes",
        {bucket, ownerId, c.authRequests, c.authAccepts, c.authRejects, c.acctRequests, c.badRequests, c.downloadBytes, c.uploadBytes});
}

DatabaseStatement ServerStatement(const ServerSample &s)
{
    return DatabaseStatement(
        "INSERT INTO server_stats (at, seconds, cpu_permille, mem_used, mem_total, net_rx, net_tx, proc_cpu_permille, "
        "proc_rss, proc_rx, proc_tx) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(at) DO NOTHING",
        {s.at, static_cast<int64_t>(s.seconds), static_cast<int64_t>(s.cpuPermille), s.memUsed, s.memTotal, s.netRx, s.netTx,
         static_cast<int64_t>(s.procCpuPermille), s.procRss, s.procRx, s.procTx});
}
} // namespace

void MetricsRepository::SaveRadius(int64_t bucket, const std::map<int64_t, RadiusCounts> &counts, RepositoryCallback<int64_t> callback)
{
    SaveRadiusBatch(RadiusBatch{{bucket, counts}}, std::move(callback));
}

void MetricsRepository::SaveRadiusBatch(const RadiusBatch &batch, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    for (const auto &period : batch)
        for (const auto &entry : period.second)
            statements->push_back(RadiusStatement(period.first, entry.first, entry.second));
    RunAll(m_database, statements, std::move(callback));
}

void MetricsRepository::SaveServerBatch(const std::vector<ServerSample> &samples, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    for (const ServerSample &sample : samples)
        statements->push_back(ServerStatement(sample));
    RunAll(m_database, statements, std::move(callback));
}

void MetricsRepository::SaveServer(const ServerSample &s, RepositoryCallback<int64_t> callback)
{
    SaveServerBatch(std::vector<ServerSample>{s}, std::move(callback));
}

void MetricsRepository::QueryRadius(int64_t ownerId, int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<RadiusPoint>> callback)
{
    if (step < 1)
        step = 1;
    std::string sql = "SELECT (bucket / CAST(? AS BIGINT)) * CAST(? AS BIGINT) AS t, SUM(auth_requests) AS a, SUM(auth_accepts) AS b, "
                      "SUM(auth_rejects) AS c, SUM(acct_requests) AS d, SUM(bad_requests) AS e, SUM(download_bytes) AS f, "
                      "SUM(upload_bytes) AS g FROM radius_stats WHERE bucket >= ? AND bucket < ?";
    std::vector<DatabaseValue> params = {step, step, from, to};
    if (ownerId != 0) {
        sql += " AND owner_id = ?";
        params.push_back(ownerId);
    }
    sql += " GROUP BY 1 ORDER BY 1";
    QueryRows<RadiusPoint>(DatabaseStatement(sql, params),
                           [](const DatabaseResult &r, size_t i) {
                               RadiusPoint p;
                               p.t = r.At(i, 0).AsInt64();
                               p.counts.authRequests = r.At(i, 1).AsInt64();
                               p.counts.authAccepts = r.At(i, 2).AsInt64();
                               p.counts.authRejects = r.At(i, 3).AsInt64();
                               p.counts.acctRequests = r.At(i, 4).AsInt64();
                               p.counts.badRequests = r.At(i, 5).AsInt64();
                               p.counts.downloadBytes = r.At(i, 6).AsInt64();
                               p.counts.uploadBytes = r.At(i, 7).AsInt64();
                               return p;
                           },
                           std::move(callback));
}

void MetricsRepository::QueryServer(int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<ServerPoint>> callback)
{
    if (step < 1)
        step = 1;
    // averages weighted by the length of each sample; the network columns become bytes per second
    QueryRows<ServerPoint>(
        DatabaseStatement(
            "SELECT (at / CAST(? AS BIGINT)) * CAST(? AS BIGINT) AS t, SUM(cpu_permille * seconds) / SUM(seconds), SUM(mem_used) / COUNT(*), "
            "SUM(mem_total) / COUNT(*), SUM(net_rx) / SUM(seconds), SUM(net_tx) / SUM(seconds), SUM(proc_cpu_permille * seconds) / SUM(seconds), "
            "SUM(proc_rss) / COUNT(*), SUM(proc_rx) / SUM(seconds), SUM(proc_tx) / SUM(seconds) "
            "FROM server_stats WHERE at >= ? AND at < ? AND seconds > 0 GROUP BY 1 ORDER BY 1",
            {step, step, from, to}),
        [](const DatabaseResult &r, size_t i) {
            ServerPoint p;
            p.t = r.At(i, 0).AsInt64();
            p.cpuPermille = static_cast<int>(r.At(i, 1).AsInt64());
            p.memUsed = r.At(i, 2).AsInt64();
            p.memTotal = r.At(i, 3).AsInt64();
            p.netRxPerSecond = r.At(i, 4).AsInt64();
            p.netTxPerSecond = r.At(i, 5).AsInt64();
            p.procCpuPermille = static_cast<int>(r.At(i, 6).AsInt64());
            p.procRss = r.At(i, 7).AsInt64();
            p.procRxPerSecond = r.At(i, 8).AsInt64();
            p.procTxPerSecond = r.At(i, 9).AsInt64();
            return p;
        },
        std::move(callback));
}

void MetricsRepository::RecordClient(int64_t ownerId, const ClientInfo &info)
{
    m_clients.Record(ownerId, Now(), info);
}

void MetricsRepository::FlushClients()
{
    std::vector<ClientRow> rows = m_clients.Take();
    if (!rows.empty())
        SaveClientBatch(rows, [](RepositoryResult<int64_t> &&) {});
}

void MetricsRepository::SaveClientBatch(const std::vector<ClientRow> &rows, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    for (const ClientRow &r : rows)
        statements->push_back(DatabaseStatement(
            "INSERT INTO client_stats (bucket, owner_id, platform, os_version, app_version, core_version, requests) VALUES (?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT (bucket, owner_id, platform, os_version, app_version, core_version) DO UPDATE SET "
            "requests = client_stats.requests + excluded.requests",
            {r.bucket, r.ownerId, r.info.platform, r.info.osVersion, r.info.appVersion, r.info.coreVersion, r.requests}));
    RunAll(m_database, statements, std::move(callback));
}

void MetricsRepository::QueryClients(int64_t ownerId, int64_t from, int64_t to, int64_t step, RepositoryCallback<std::vector<ClientRow>> callback)
{
    if (step < kClientStatsBucket)
        step = kClientStatsBucket;
    std::string sql = "SELECT (bucket / CAST(? AS BIGINT)) * CAST(? AS BIGINT) AS t, platform, os_version, app_version, core_version, "
                      "SUM(requests) FROM client_stats WHERE bucket >= ? AND bucket < ?";
    std::vector<DatabaseValue> params = {step, step, from, to};
    if (ownerId != 0) {
        sql += " AND owner_id = ?";
        params.push_back(ownerId);
    }
    sql += " GROUP BY 1, 2, 3, 4, 5 ORDER BY 1";
    QueryRows<ClientRow>(DatabaseStatement(sql, params),
                         [ownerId](const DatabaseResult &r, size_t i) {
                             ClientRow row;
                             row.bucket = r.At(i, 0).AsInt64();
                             row.ownerId = ownerId;
                             row.info.platform = r.At(i, 1).AsString();
                             row.info.osVersion = r.At(i, 2).AsString();
                             row.info.appVersion = r.At(i, 3).AsString();
                             row.info.coreVersion = r.At(i, 4).AsString();
                             row.requests = r.At(i, 5).AsInt64();
                             return row;
                         },
                         std::move(callback));
}

void MetricsRepository::Prune(int radiusDays, int serverDays, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    if (radiusDays > 0)
    {
        statements->push_back(DatabaseStatement("DELETE FROM radius_stats WHERE bucket < ?", {now - static_cast<int64_t>(radiusDays) * 86400}));
        statements->push_back(DatabaseStatement("DELETE FROM client_stats WHERE bucket < ?", {now - static_cast<int64_t>(radiusDays) * 86400}));
    }
    if (serverDays > 0)
        statements->push_back(DatabaseStatement("DELETE FROM server_stats WHERE at < ?", {now - static_cast<int64_t>(serverDays) * 86400}));
    RunAll(m_database, statements, std::move(callback));
}

void MetricsRepository::PruneFromSettings(RepositoryCallback<int64_t> callback)
{
    Run(DatabaseStatement("SELECT name, value FROM settings WHERE name IN ('stats.radius_days', 'stats.server_days')"),
        [this, callback](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
                return;
            }
            int radiusDays = 30, serverDays = 7;
            for (size_t i = 0; i < result.RowCount(); ++i) {
                const int days = std::atoi(result.At(i, "value").AsString().c_str());
                if (result.At(i, "name").AsString() == "stats.radius_days")
                    radiusDays = days;
                else
                    serverDays = days;
            }
            Prune(radiusDays, serverDays, callback);
        });
}

} // namespace mikrobase
