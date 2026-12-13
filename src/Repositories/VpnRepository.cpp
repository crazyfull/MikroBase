#include "VpnRepository.h"

#include <set>

#include "Core/BinaryText.h"

namespace mikrobase {

namespace {

std::string JoinProtocols(const std::vector<std::string> &protocols)
{
    std::string out;
    for (const std::string &p : protocols) {
        if (!out.empty())
            out += ',';
        out += p;
    }
    return out;
}

std::vector<std::string> SplitProtocols(const std::string &text)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t comma = text.find(',', start);
        if (comma == std::string::npos)
            comma = text.size();
        if (comma > start)
            out.push_back(text.substr(start, comma - start));
        start = comma + 1;
    }
    return out;
}

const char *ConfigColumns =
    "id, owner_id, name, host, port, country, protocols, sni, header, udp_over_tcp, min_tunnels, max_tunnels, sort_order, enable, created_at, updated_at";

VpnConfig MapConfig(const DatabaseResult &r, size_t row)
{
    VpnConfig c;
    c.id = r.At(row, "id").AsInt64();
    c.ownerId = r.At(row, "owner_id").AsInt64();
    c.name = r.At(row, "name").AsString();
    c.host = r.At(row, "host").AsString();
    c.port = static_cast<int>(r.At(row, "port").AsInt64());
    c.country = r.At(row, "country").AsString();
    c.protocols = SplitProtocols(r.At(row, "protocols").AsString());
    c.sni = r.At(row, "sni").AsString();
    if (!BinaryText::FromBase64(r.At(row, "header").AsString(), c.header))        // stored as base64 text (it may be binary)
        c.header.clear();
    c.udpOverTcp = r.At(row, "udp_over_tcp").AsInt64() != 0;
    c.minTunnels = static_cast<int>(r.At(row, "min_tunnels").AsInt64());
    c.maxTunnels = static_cast<int>(r.At(row, "max_tunnels").AsInt64());
    c.sortOrder = static_cast<int>(r.At(row, "sort_order").AsInt64());
    c.enable = r.At(row, "enable").AsInt64() != 0;
    c.createdAt = r.At(row, "created_at").AsInt64();
    c.updatedAt = r.At(row, "updated_at").AsInt64();
    return c;
}

const char *NoticeColumns = "n.id, n.owner_id, n.title, n.body, n.direction, n.max_views, n.enable, n.starts_at, n.ends_at, n.created_at, n.updated_at";

VpnNotice MapNotice(const DatabaseResult &r, size_t row)
{
    VpnNotice n;
    n.id = r.At(row, "id").AsInt64();
    n.ownerId = r.At(row, "owner_id").AsInt64();
    n.title = r.At(row, "title").AsString();
    n.body = r.At(row, "body").AsString();
    n.direction = r.At(row, "direction").AsString();
    n.maxViews = static_cast<int>(r.At(row, "max_views").AsInt64());
    n.enable = r.At(row, "enable").AsInt64() != 0;
    n.startsAt = r.At(row, "starts_at").AsInt64();
    n.endsAt = r.At(row, "ends_at").AsInt64();
    n.createdAt = r.At(row, "created_at").AsInt64();
    n.updatedAt = r.At(row, "updated_at").AsInt64();
    return n;
}

} // namespace

// ---------------------------------------------------------------- settings

void VpnRepository::GetSettings(int64_t ownerId, RepositoryCallback<VpnSettings> callback)
{
    QueryOne<VpnSettings>(
        DatabaseStatement("SELECT owner_id, dns, refresh_minutes, updated_at FROM vpn_settings WHERE owner_id = ?", {ownerId}),
        [](const DatabaseResult &r, size_t row) {
            VpnSettings s;
            s.ownerId = r.At(row, "owner_id").AsInt64();
            s.dns = r.At(row, "dns").AsString();
            s.refreshMinutes = static_cast<int>(r.At(row, "refresh_minutes").AsInt64());
            s.updatedAt = r.At(row, "updated_at").AsInt64();
            return s;
        },
        [ownerId, callback](RepositoryResult<std::optional<VpnSettings>> &&result) {
            if (!result.ok) {
                callback(RepositoryResult<VpnSettings>::Failure(result.error));
                return;
            }
            VpnSettings s;
            s.ownerId = ownerId;
            if (result.value)
                s = *result.value;
            callback(RepositoryResult<VpnSettings>::Success(s));
        });
}

void VpnRepository::SaveSettings(const VpnSettings &s, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("INSERT INTO vpn_settings(owner_id, dns, refresh_minutes, updated_at) VALUES(?, ?, ?, ?) "
                                      "ON CONFLICT(owner_id) DO UPDATE SET dns = excluded.dns, refresh_minutes = excluded.refresh_minutes, "
                                      "updated_at = excluded.updated_at",
                                      {s.ownerId, s.dns, static_cast<int64_t>(s.refreshMinutes), Now()}),
                    std::move(callback));
}

// ---------------------------------------------------------------- configs

void VpnRepository::CreateConfig(const VpnConfig &c, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    InsertReturningId(
        DatabaseStatement("INSERT INTO vpn_configs(owner_id, name, host, port, country, protocols, sni, header, udp_over_tcp, min_tunnels, "
                          "max_tunnels, sort_order, enable, created_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                          "(SELECT COALESCE(MAX(sort_order), 0) + 1 FROM vpn_configs WHERE owner_id = ?), ?, ?, ?) RETURNING id",
                          {c.ownerId, c.name, c.host, static_cast<int64_t>(c.port), c.country, JoinProtocols(c.protocols), c.sni, BinaryText::ToBase64(c.header),
                           static_cast<int64_t>(c.udpOverTcp ? 1 : 0), static_cast<int64_t>(c.minTunnels), static_cast<int64_t>(c.maxTunnels),
                           c.ownerId, static_cast<int64_t>(c.enable ? 1 : 0), now, now}),
        std::move(callback));
}

void VpnRepository::UpdateConfig(const VpnConfig &c, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(
        DatabaseStatement("UPDATE vpn_configs SET name = ?, host = ?, port = ?, country = ?, protocols = ?, sni = ?, header = ?, "
                          "udp_over_tcp = ?, min_tunnels = ?, max_tunnels = ?, enable = ?, updated_at = ? WHERE id = ? AND owner_id = ?",
                          {c.name, c.host, static_cast<int64_t>(c.port), c.country, JoinProtocols(c.protocols), c.sni, BinaryText::ToBase64(c.header),
                           static_cast<int64_t>(c.udpOverTcp ? 1 : 0), static_cast<int64_t>(c.minTunnels), static_cast<int64_t>(c.maxTunnels),
                           static_cast<int64_t>(c.enable ? 1 : 0), Now(), c.id, c.ownerId}),
        std::move(callback));
}

void VpnRepository::DeleteConfig(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM vpn_configs WHERE id = ? AND owner_id = ?", {id, ownerId}), std::move(callback));
}

void VpnRepository::FindConfig(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<VpnConfig>> callback)
{
    QueryOne<VpnConfig>(DatabaseStatement(std::string("SELECT ") + ConfigColumns + " FROM vpn_configs WHERE id = ? AND owner_id = ?", {id, ownerId}),
                        MapConfig, std::move(callback));
}

void VpnRepository::ListConfigs(int64_t ownerId, bool onlyEnabled, RepositoryCallback<std::vector<VpnConfig>> callback)
{
    QueryRows<VpnConfig>(DatabaseStatement(std::string("SELECT ") + ConfigColumns + " FROM vpn_configs WHERE owner_id = ?" +
                                               (onlyEnabled ? " AND enable = 1" : "") + " ORDER BY sort_order, id",
                                           {ownerId}),
                         MapConfig, std::move(callback));
}

void VpnRepository::RunSequence(std::shared_ptr<std::vector<DatabaseStatement>> statements, RepositoryCallback<int64_t> callback)
{
    auto step = std::make_shared<std::function<void(size_t, int64_t)>>();
    *step = [this, statements, callback, step](size_t index, int64_t changed) {
        if (index >= statements->size()) {
            callback(RepositoryResult<int64_t>::Success(changed));
            return;
        }
        Run((*statements)[index], [statements, callback, step, index, changed](DatabaseResult &&result) {
            if (!result.Ok()) {
                callback(RepositoryResult<int64_t>::Failure(result.Error()));
                return;
            }
            (*step)(index + 1, changed + result.AffectedRows());
        });
    };
    (*step)(0, 0);
}

void VpnRepository::SetConfigOrder(int64_t ownerId, const std::vector<int64_t> &ids, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    std::set<int64_t> seen;
    int64_t position = 1;
    for (int64_t id : ids) {
        if (!seen.insert(id).second)
            continue;
        statements->push_back(DatabaseStatement("UPDATE vpn_configs SET sort_order = ? WHERE id = ? AND owner_id = ?", {position++, id, ownerId}));
    }
    // the configs that were not named keep their order behind the named ones
    if (!seen.empty()) {
        std::string list;
        for (int64_t id : seen)
            list += (list.empty() ? "" : ",") + std::to_string(id);
        statements->push_back(DatabaseStatement("UPDATE vpn_configs SET sort_order = sort_order + ? WHERE owner_id = ? AND id NOT IN (" + list + ")",
                                                {position, ownerId}));
    }
    RunSequence(statements, std::move(callback));
}

// ---------------------------------------------------------------- notices

void VpnRepository::CreateNotice(const VpnNotice &n, RepositoryCallback<int64_t> callback)
{
    const int64_t now = Now();
    InsertReturningId(DatabaseStatement("INSERT INTO vpn_notices(owner_id, title, body, direction, max_views, enable, starts_at, ends_at, "
                                        "created_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id",
                                        {n.ownerId, n.title, n.body, n.direction, static_cast<int64_t>(n.maxViews),
                                         static_cast<int64_t>(n.enable ? 1 : 0), n.startsAt, n.endsAt, now, now}),
                      std::move(callback));
}

void VpnRepository::UpdateNotice(const VpnNotice &n, bool resetViews, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    statements->push_back(DatabaseStatement("UPDATE vpn_notices SET title = ?, body = ?, direction = ?, max_views = ?, enable = ?, starts_at = ?, "
                                            "ends_at = ?, updated_at = ? WHERE id = ? AND owner_id = ?",
                                            {n.title, n.body, n.direction, static_cast<int64_t>(n.maxViews), static_cast<int64_t>(n.enable ? 1 : 0),
                                             n.startsAt, n.endsAt, Now(), n.id, n.ownerId}));
    if (resetViews)
        statements->push_back(DatabaseStatement("DELETE FROM vpn_notice_views WHERE notice_id IN (SELECT id FROM vpn_notices WHERE id = ? AND owner_id = ?)",
                                                {n.id, n.ownerId}));
    // the value is the number of notices changed (the first statement), not the views removed
    RunSequence(statements, [callback, resetViews](RepositoryResult<int64_t> &&result) {
        (void)resetViews;
        callback(std::move(result));
    });
}

void VpnRepository::DeleteNotice(int64_t ownerId, int64_t id, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("DELETE FROM vpn_notices WHERE id = ? AND owner_id = ?", {id, ownerId}), std::move(callback));
}

void VpnRepository::FindNotice(int64_t ownerId, int64_t id, RepositoryCallback<std::optional<VpnNotice>> callback)
{
    QueryOne<VpnNotice>(DatabaseStatement(std::string("SELECT ") + NoticeColumns + " FROM vpn_notices n WHERE n.id = ? AND n.owner_id = ?", {id, ownerId}),
                        MapNotice, std::move(callback));
}

void VpnRepository::ListNotices(int64_t ownerId, RepositoryCallback<std::vector<VpnNotice>> callback)
{
    QueryRows<VpnNotice>(DatabaseStatement(std::string("SELECT ") + NoticeColumns + " FROM vpn_notices n WHERE n.owner_id = ? ORDER BY n.id DESC", {ownerId}),
                         MapNotice, std::move(callback));
}

void VpnRepository::ListNoticesFor(int64_t ownerId, int64_t userId, int64_t now, RepositoryCallback<std::vector<VpnNotice>> callback)
{
    QueryRows<VpnNotice>(
        DatabaseStatement(std::string("SELECT ") + NoticeColumns +
                              " FROM vpn_notices n LEFT JOIN vpn_notice_views v ON v.notice_id = n.id AND v.user_id = ? "
                              "WHERE n.owner_id = ? AND n.enable = 1 AND (n.starts_at = 0 OR n.starts_at <= ?) AND (n.ends_at = 0 OR n.ends_at > ?) "
                              "AND (n.max_views = 0 OR COALESCE(v.views, 0) < n.max_views) ORDER BY n.id",
                          {userId, ownerId, now, now}),
        MapNotice, std::move(callback));
}

void VpnRepository::MarkNoticesSeen(int64_t ownerId, int64_t userId, const std::vector<int64_t> &ids, RepositoryCallback<int64_t> callback)
{
    auto statements = std::make_shared<std::vector<DatabaseStatement>>();
    std::set<int64_t> seen;
    const int64_t now = Now();
    for (int64_t id : ids) {
        if (!seen.insert(id).second)
            continue;
        statements->push_back(DatabaseStatement(
            "INSERT INTO vpn_notice_views(notice_id, user_id, views, last_at) SELECT id, ?, 1, ? FROM vpn_notices WHERE id = ? AND owner_id = ? "
            "ON CONFLICT(notice_id, user_id) DO UPDATE SET views = vpn_notice_views.views + 1, last_at = excluded.last_at",
            {userId, now, id, ownerId}));
    }
    RunSequence(statements, std::move(callback));
}

void VpnRepository::CountNoticeViewers(int64_t ownerId, RepositoryCallback<std::vector<std::pair<int64_t, int64_t>>> callback)
{
    QueryRows<std::pair<int64_t, int64_t>>(
        DatabaseStatement("SELECT v.notice_id AS notice_id, COUNT(*) AS viewers FROM vpn_notice_views v JOIN vpn_notices n ON n.id = v.notice_id "
                          "WHERE n.owner_id = ? GROUP BY v.notice_id",
                          {ownerId}),
        [](const DatabaseResult &r, size_t row) { return std::make_pair(r.At(row, "notice_id").AsInt64(), r.At(row, "viewers").AsInt64()); },
        std::move(callback));
}

} // namespace mikrobase
