#ifndef MIKROBASE_STARTUPCONFIG_H
#define MIKROBASE_STARTUPCONFIG_H

#include <string>

#include "Database/DatabaseConfig.h"

namespace mikrobase {

// What must be known before the database is open (so it cannot live in the settings table):
// the database itself, the listen address and TLS. Read from a small "key = value" file.
//
//   db.type = sqlite                    # sqlite | postgres
//   db.sqlite_path = mikrobase.db
//   db.postgres = host=127.0.0.1 port=5432 dbname=mikrobase user=mikrobase password=...
//   listen = 0.0.0.0
//   web.https_enabled = false           # the web server over HTTPS as well
//   web.https_port = 8443
//   web.force_https = false             # the plain HTTP port only redirects to HTTPS
//   tls.cert = /path/cert.pem           # empty: a self-signed certificate is made
//   tls.key = /path/key.pem
//   ui.admin_dir = /opt/mikrobase/ui/admin   # empty: "ui/admin" next to the executable
//   ui.user_dir = /opt/mikrobase/ui/user
struct StartupConfig
{
    DatabaseConfig database;
    std::string listenIp = "0.0.0.0";
    bool httpsEnabled = false;
    unsigned httpsPort = 8443;
    bool forceHttps = false;
    std::string uiAdminDir;
    std::string uiUserDir;
    std::string tlsCert;
    std::string tlsKey;

    // A missing file is not an error (defaults are used); a malformed one is.
    bool Load(const std::string &path, std::string &error);
    // Writes the file (used when the panel switches the database).
    bool Save(const std::string &path, std::string &error) const;
};

} // namespace mikrobase

#endif // MIKROBASE_STARTUPCONFIG_H
