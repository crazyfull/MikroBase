#ifndef MIKROBASE_SETTINGKEYS_H
#define MIKROBASE_SETTINGKEYS_H

namespace mikrobase {

// Names of the rows of the settings table. The database connection itself (SQLite path or PostgreSQL
// connection string) cannot be stored in the database: it belongs to the start-up configuration.
namespace SettingKeys {
    constexpr const char *AuthPort = "radius.auth_port";   // Access-Request, default 1812
    constexpr const char *AcctPort = "radius.acct_port";   // Accounting-Request, default 1813
    constexpr const char *CoaPort = "radius.coa_port";     // default CoA port given to new routers, default 3799
    constexpr const char *WebPort = "web.port";            // the web server (owner panels and user portals of all owners), default 8080
    constexpr const char *InterimSeconds = "radius.interim_interval";   // Acct-Interim-Interval given to routers, default 60
    constexpr const char *MaxSessionsPerUser = "radius.max_sessions_per_user"; // newest sessions kept for each user (ring), default 100
    constexpr const char *WebSessionMinutes = "web.session_minutes"; // a panel / portal sign-in ends after this many idle minutes, default 10080 (7 days)
    constexpr const char *SessionKeepDays = "radius.session_keep_days"; // ended sessions older than this are deleted, 0 = keep, default 90

    // How long the history of the dashboard is kept (days).
    constexpr const char *StatsRadiusDays = "stats.radius_days";   // requests and traffic per 5 minutes, default 30
    constexpr const char *StatsRadiusInterval = "stats.radius_interval";   // seconds per saved RADIUS point, default 60
    constexpr const char *StatsServerInterval = "stats.server_interval";   // seconds between two server samples, default 5
    constexpr const char *StatsServerDays = "stats.server_days";   // CPU, memory and network of the server and of MikroBase, default 7

    // Cloud backup (Google Drive). Main owner only; never copied into a backup file.
    constexpr const char *CloudClientId = "cloud.client_id";
    constexpr const char *CloudClientSecret = "cloud.client_secret";
    constexpr const char *CloudRefreshToken = "cloud.refresh_token";
    constexpr const char *CloudFolder = "cloud.folder";                   // X in Mikrobase/X, default "default"
    constexpr const char *CloudAutoEnabled = "cloud.auto_enabled";        // 0 / 1
    constexpr const char *CloudAutoHours = "cloud.auto_hours";            // a full backup every N hours, default 24
    constexpr const char *CloudKeepBackups = "cloud.keep_backups";        // newest N backups kept per scope (ring), default 7
    constexpr const char *CloudMinIntervalMinutes = "cloud.min_interval_minutes"; // least gap between two backups of one scope, default 10
    constexpr const char *CloudHistoryKeep = "cloud.history_keep";        // last N backups / restores in the report, default 100
}

} // namespace mikrobase

#endif // MIKROBASE_SETTINGKEYS_H
