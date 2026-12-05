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
}

} // namespace mikrobase

#endif // MIKROBASE_SETTINGKEYS_H
