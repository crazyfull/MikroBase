#ifndef MIKROBASE_SETTINGKEYS_H
#define MIKROBASE_SETTINGKEYS_H

namespace mikrobase {

// Names of the rows of the settings table. The database connection itself (SQLite path or PostgreSQL
// connection string) cannot be stored in the database: it belongs to the start-up configuration.
namespace SettingKeys {
    constexpr const char *AuthPort = "radius.auth_port";   // Access-Request, default 1812
    constexpr const char *AcctPort = "radius.acct_port";   // Accounting-Request, default 1813
    constexpr const char *CoaPort = "radius.coa_port";     // default CoA port given to new routers, default 3799
    constexpr const char *WebPort = "web.port";            // owner panel and its API, default 8080
    constexpr const char *UserPort = "web.user_port";      // end user portal (own address), default 8081
    constexpr const char *InterimSeconds = "radius.interim_interval";   // Acct-Interim-Interval given to routers, default 60
    constexpr const char *SessionKeepDays = "radius.session_keep_days"; // ended sessions older than this are deleted, 0 = keep, default 90
}

} // namespace mikrobase

#endif // MIKROBASE_SETTINGKEYS_H
