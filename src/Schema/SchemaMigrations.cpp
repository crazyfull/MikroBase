#include "SchemaMigrations.h"

namespace mikrobase {

// Only types and syntax that SQLite and PostgreSQL share are used:
// TEXT, INTEGER, BIGINT, INTEGER 0/1 as boolean, unix seconds as time, CREATE ... IF NOT EXISTS.
static const char *InitialSchema = R"SQL(
CREATE TABLE IF NOT EXISTS owners (
    id {PK},
    username TEXT NOT NULL UNIQUE,
    password_hash TEXT NOT NULL,
    name TEXT NOT NULL DEFAULT '',
    enable INTEGER NOT NULL DEFAULT 1,
    is_main INTEGER NOT NULL DEFAULT 0,
    default_password INTEGER NOT NULL DEFAULT 0,
    created_at BIGINT NOT NULL
);

CREATE TABLE IF NOT EXISTS users (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    username TEXT NOT NULL,
    password TEXT NOT NULL,
    shared_users INTEGER NOT NULL DEFAULT 1,
    enable INTEGER NOT NULL DEFAULT 1,
    comment TEXT NOT NULL DEFAULT '',
    created_at BIGINT NOT NULL,
    UNIQUE (owner_id, username)
);

CREATE TABLE IF NOT EXISTS routers (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    address TEXT NOT NULL UNIQUE,
    secret TEXT NOT NULL,
    coa_port INTEGER NOT NULL DEFAULT 3799,
    coa_secret TEXT NOT NULL DEFAULT '',
    enable INTEGER NOT NULL DEFAULT 1
);

CREATE TABLE IF NOT EXISTS profiles (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    name_for_users TEXT NOT NULL DEFAULT '',
    validity_seconds BIGINT NOT NULL DEFAULT 0,
    start_with TEXT NOT NULL DEFAULT 'first-auth',
    download_limit BIGINT NOT NULL DEFAULT 0,
    upload_limit BIGINT NOT NULL DEFAULT 0,
    rate_limit TEXT NOT NULL DEFAULT '',
    UNIQUE (owner_id, name)
);

CREATE TABLE IF NOT EXISTS user_profiles (
    id {PK},
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    profile_id BIGINT NOT NULL REFERENCES profiles(id) ON DELETE RESTRICT,
    status TEXT NOT NULL DEFAULT 'waiting',
    assigned_at BIGINT NOT NULL,
    started_at BIGINT NOT NULL DEFAULT 0,
    expires_at BIGINT NOT NULL DEFAULT 0,
    download_remaining BIGINT NOT NULL DEFAULT -1,
    upload_remaining BIGINT NOT NULL DEFAULT -1
);

CREATE TABLE IF NOT EXISTS sessions (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    router_id BIGINT NOT NULL REFERENCES routers(id) ON DELETE CASCADE,
    username TEXT NOT NULL,
    acct_session_id TEXT NOT NULL,
    framed_ip TEXT NOT NULL DEFAULT '',
    calling_station_id TEXT NOT NULL DEFAULT '',
    started_at BIGINT NOT NULL,
    last_update BIGINT NOT NULL,
    ended_at BIGINT NOT NULL DEFAULT 0,
    download_bytes BIGINT NOT NULL DEFAULT 0,
    upload_bytes BIGINT NOT NULL DEFAULT 0,
    terminate_cause TEXT NOT NULL DEFAULT '',
    active INTEGER NOT NULL DEFAULT 1
);

CREATE TABLE IF NOT EXISTS settings (
    name TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_users_owner ON users(owner_id);
CREATE INDEX IF NOT EXISTS idx_routers_owner ON routers(owner_id);
CREATE INDEX IF NOT EXISTS idx_profiles_owner ON profiles(owner_id);
CREATE INDEX IF NOT EXISTS idx_user_profiles_user ON user_profiles(user_id);
CREATE INDEX IF NOT EXISTS idx_sessions_owner ON sessions(owner_id);
CREATE INDEX IF NOT EXISTS idx_sessions_user ON sessions(user_id);
CREATE INDEX IF NOT EXISTS idx_sessions_active ON sessions(active);
CREATE INDEX IF NOT EXISTS idx_sessions_acct ON sessions(router_id, acct_session_id);
)SQL";

// Where each owner's panels live: a domain / sub-domain and a path for the owner panel and for the user portal.
// Empty = not set (the default panel "/" and portal "/portal" of the server are used).
static const char *OwnerSitesSchema = R"SQL(
ALTER TABLE owners ADD COLUMN panel_host TEXT NOT NULL DEFAULT '';
ALTER TABLE owners ADD COLUMN panel_path TEXT NOT NULL DEFAULT '';
ALTER TABLE owners ADD COLUMN portal_host TEXT NOT NULL DEFAULT '';
ALTER TABLE owners ADD COLUMN portal_path TEXT NOT NULL DEFAULT '';
)SQL";

// An owner may have several domains for its panel and portal (a domain can change, the old ones must keep working).
// The four columns of migration 2 stay in the table but are not used any more.
static const char *OwnerSiteListSchema = R"SQL(
CREATE TABLE owner_sites (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    kind TEXT NOT NULL,
    host TEXT NOT NULL DEFAULT '',
    path TEXT NOT NULL DEFAULT '',
    created_at BIGINT NOT NULL DEFAULT 0,
    UNIQUE (host, path)
);
CREATE INDEX idx_owner_sites_owner ON owner_sites(owner_id);
INSERT INTO owner_sites(owner_id, kind, host, path, created_at)
    SELECT id, 'panel', panel_host, panel_path, created_at FROM owners WHERE panel_host <> '' OR panel_path <> '';
INSERT INTO owner_sites(owner_id, kind, host, path, created_at)
    SELECT id, 'portal', portal_host, portal_path, created_at FROM owners WHERE portal_host <> '' OR portal_path <> '';
)SQL";

// How many requests the app API gets, per kind of client (platform, system, app and core version), per 5 minutes.
static const char *ClientStatsSchema = R"SQL(
CREATE TABLE client_stats (
    bucket BIGINT NOT NULL,
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    platform TEXT NOT NULL DEFAULT '',
    os_version TEXT NOT NULL DEFAULT '',
    app_version TEXT NOT NULL DEFAULT '',
    core_version TEXT NOT NULL DEFAULT '',
    requests BIGINT NOT NULL DEFAULT 0,
    PRIMARY KEY (bucket, owner_id, platform, os_version, app_version, core_version)
);
CREATE INDEX idx_client_stats_owner ON client_stats(owner_id, bucket);
)SQL";

// Customer contact data, traffic of both directions together, totals per user, statistics per router.
static const char *UserDataSchema = R"SQL(
ALTER TABLE users RENAME COLUMN comment TO description;
ALTER TABLE users ADD COLUMN phone TEXT NOT NULL DEFAULT '';
ALTER TABLE users ADD COLUMN email TEXT NOT NULL DEFAULT '';
ALTER TABLE users ADD COLUMN telegram TEXT NOT NULL DEFAULT '';
ALTER TABLE users ADD COLUMN total_download BIGINT NOT NULL DEFAULT 0;
ALTER TABLE users ADD COLUMN total_upload BIGINT NOT NULL DEFAULT 0;
ALTER TABLE users ADD COLUMN total_uptime BIGINT NOT NULL DEFAULT 0;
UPDATE users SET username = LOWER(username)
    WHERE username <> LOWER(username)
      AND NOT EXISTS (SELECT 1 FROM users other WHERE other.owner_id = users.owner_id AND other.username = LOWER(users.username));
ALTER TABLE profiles ADD COLUMN total_limit BIGINT NOT NULL DEFAULT 0;
ALTER TABLE user_profiles ADD COLUMN total_remaining BIGINT NOT NULL DEFAULT -1;
CREATE TABLE router_stats (
    router_id BIGINT NOT NULL PRIMARY KEY REFERENCES routers(id) ON DELETE CASCADE,
    auth_requests BIGINT NOT NULL DEFAULT 0,
    auth_accepts BIGINT NOT NULL DEFAULT 0,
    auth_rejects BIGINT NOT NULL DEFAULT 0,
    acct_requests BIGINT NOT NULL DEFAULT 0,
    bad_requests BIGINT NOT NULL DEFAULT 0,
    reset_at BIGINT NOT NULL DEFAULT 0
);
)SQL";

// The moment a profile expired is kept, so the time that was left (and the date) can still be shown.
static const char *ProfileEndedSchema = R"SQL(
ALTER TABLE user_profiles ADD COLUMN ended_at BIGINT NOT NULL DEFAULT 0;
UPDATE user_profiles SET ended_at = CASE WHEN expires_at > 0 THEN expires_at ELSE started_at END WHERE status = 'expired';
ALTER TABLE owners ADD COLUMN clean_days BIGINT NOT NULL DEFAULT 0;
)SQL";

// Traffic per member and period (30 days): written in batches, kept when users are deleted.
static const char *MemberTrafficSchema = R"SQL(
CREATE TABLE IF NOT EXISTS member_traffic (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    period_start BIGINT NOT NULL,
    period_end BIGINT NOT NULL,
    download_bytes BIGINT NOT NULL DEFAULT 0,
    upload_bytes BIGINT NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_member_traffic_owner ON member_traffic(owner_id, period_start);
)SQL";

// History of the backups and restores to the cloud (not part of a backup itself).
static const char *CloudLogSchema = R"SQL(
CREATE TABLE IF NOT EXISTS cloud_log (
    id {PK},
    at BIGINT NOT NULL,
    owner_id BIGINT NOT NULL DEFAULT 0,
    owner_name TEXT NOT NULL DEFAULT '',
    action TEXT NOT NULL,
    scope TEXT NOT NULL,
    file_name TEXT NOT NULL DEFAULT '',
    success INTEGER NOT NULL DEFAULT 0,
    message TEXT NOT NULL DEFAULT '',
    seconds INTEGER NOT NULL DEFAULT 0,
    size_bytes BIGINT NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_cloud_log_at ON cloud_log(at);
)SQL";

// History for the dashboard: what the routers asked and how much traffic they reported (per member and 5 minutes),
// and how busy the server and the MikroBase process were (every minute).
static const char *StatsHistorySchema = R"SQL(
CREATE TABLE radius_stats (
    bucket BIGINT NOT NULL,
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    auth_requests BIGINT NOT NULL DEFAULT 0,
    auth_accepts BIGINT NOT NULL DEFAULT 0,
    auth_rejects BIGINT NOT NULL DEFAULT 0,
    acct_requests BIGINT NOT NULL DEFAULT 0,
    bad_requests BIGINT NOT NULL DEFAULT 0,
    download_bytes BIGINT NOT NULL DEFAULT 0,
    upload_bytes BIGINT NOT NULL DEFAULT 0,
    PRIMARY KEY (bucket, owner_id)
);
CREATE TABLE server_stats (
    at BIGINT NOT NULL PRIMARY KEY,
    seconds INTEGER NOT NULL DEFAULT 60,
    cpu_permille INTEGER NOT NULL DEFAULT 0,
    mem_used BIGINT NOT NULL DEFAULT 0,
    mem_total BIGINT NOT NULL DEFAULT 0,
    net_rx BIGINT NOT NULL DEFAULT 0,
    net_tx BIGINT NOT NULL DEFAULT 0,
    proc_cpu_permille INTEGER NOT NULL DEFAULT 0,
    proc_rss BIGINT NOT NULL DEFAULT 0,
    proc_rx BIGINT NOT NULL DEFAULT 0,
    proc_tx BIGINT NOT NULL DEFAULT 0
);
)SQL";

// What the VPN app receives from a member: general settings (one row per owner), server entries (configs), notices and how
// often a user has seen a notice. The header (handshake bytes) is stored as base64 text, so it can hold binary.
static const char *VpnSchema = R"SQL(
CREATE TABLE IF NOT EXISTS vpn_settings (
    owner_id BIGINT NOT NULL PRIMARY KEY REFERENCES owners(id) ON DELETE CASCADE,
    dns TEXT NOT NULL DEFAULT '',
    refresh_minutes INTEGER NOT NULL DEFAULT 30,
    updated_at BIGINT NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS vpn_configs (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    name TEXT NOT NULL,
    host TEXT NOT NULL,
    port INTEGER NOT NULL,
    country TEXT NOT NULL DEFAULT '',
    protocols TEXT NOT NULL DEFAULT 'tcp',
    sni TEXT NOT NULL DEFAULT '',
    header TEXT NOT NULL DEFAULT '',
    udp_over_tcp INTEGER NOT NULL DEFAULT 0,
    min_tunnels INTEGER NOT NULL DEFAULT 1,
    max_tunnels INTEGER NOT NULL DEFAULT 4,
    sort_order INTEGER NOT NULL DEFAULT 0,
    enable INTEGER NOT NULL DEFAULT 1,
    created_at BIGINT NOT NULL DEFAULT 0,
    updated_at BIGINT NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_vpn_configs_owner ON vpn_configs(owner_id, sort_order);
CREATE TABLE IF NOT EXISTS vpn_notices (
    id {PK},
    owner_id BIGINT NOT NULL REFERENCES owners(id) ON DELETE CASCADE,
    title TEXT NOT NULL DEFAULT '',
    body TEXT NOT NULL,
    direction TEXT NOT NULL DEFAULT 'auto',
    max_views INTEGER NOT NULL DEFAULT 0,
    enable INTEGER NOT NULL DEFAULT 1,
    starts_at BIGINT NOT NULL DEFAULT 0,
    ends_at BIGINT NOT NULL DEFAULT 0,
    created_at BIGINT NOT NULL DEFAULT 0,
    updated_at BIGINT NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS idx_vpn_notices_owner ON vpn_notices(owner_id);
CREATE TABLE IF NOT EXISTS vpn_notice_views (
    notice_id BIGINT NOT NULL REFERENCES vpn_notices(id) ON DELETE CASCADE,
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    views INTEGER NOT NULL DEFAULT 0,
    last_at BIGINT NOT NULL DEFAULT 0,
    PRIMARY KEY (notice_id, user_id)
);
)SQL";

// How long the VPN app waits before it connects again after its user was disconnected (RADIUS Disconnect-Request).
static const char *VpnReconnectDelaySchema = R"SQL(
ALTER TABLE vpn_settings ADD COLUMN reconnect_delay_seconds INTEGER NOT NULL DEFAULT 15;
)SQL";

const std::vector<SchemaMigration> &SchemaMigrationList()
{
    static const std::vector<SchemaMigration> migrations = {
        {1, "initial schema", InitialSchema},
        {2, "owner panel and portal addresses", OwnerSitesSchema},
        {3, "user contact data, total limit, user totals, router statistics", UserDataSchema},
        {4, "expiry time of user profiles, automatic clean-up of old expired users", ProfileEndedSchema},
        {5, "traffic per member", MemberTrafficSchema},
        {6, "cloud backup history", CloudLogSchema},
        {7, "radius and server statistics history", StatsHistorySchema},
        {8, "vpn app: settings, configs, notices", VpnSchema},
        {9, "several panel / portal addresses per owner", OwnerSiteListSchema},
        {10, "history of the requests of the app API", ClientStatsSchema},
        {11, "vpn app: wait after a disconnect", VpnReconnectDelaySchema},
    };
    return migrations;
}

} // namespace mikrobase
