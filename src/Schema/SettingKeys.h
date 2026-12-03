#ifndef MIKROBASE_SETTINGKEYS_H
#define MIKROBASE_SETTINGKEYS_H

namespace mikrobase {

// Names of the rows of the settings table. The database connection itself (SQLite path or PostgreSQL
// connection string) cannot be stored in the database: it belongs to the start-up configuration.
namespace SettingKeys {
    constexpr const char *AuthPort = "radius.auth_port";   // Access-Request, default 1812
    constexpr const char *AcctPort = "radius.acct_port";   // Accounting-Request, default 1813
    constexpr const char *CoaPort = "radius.coa_port";     // default CoA port given to new routers, default 3799
    constexpr const char *WebPort = "web.port";            // panel and web API, default 8080
}

} // namespace mikrobase

#endif // MIKROBASE_SETTINGKEYS_H
