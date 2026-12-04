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
//   web.https_port = 0                  # owner panel over HTTPS (0 = off)
//   web.user_https_port = 0             # user portal over HTTPS (0 = off)
//   tls.cert = /path/cert.pem           # empty: a self-signed certificate is made
//   tls.key = /path/key.pem
struct StartupConfig
{
    DatabaseConfig database;
    std::string listenIp = "0.0.0.0";
    unsigned httpsPort = 0;
    unsigned userHttpsPort = 0;
    std::string tlsCert;
    std::string tlsKey;

    // A missing file is not an error (defaults are used); a malformed one is.
    bool Load(const std::string &path, std::string &error);
    // Writes the file (used when the panel switches the database).
    bool Save(const std::string &path, std::string &error) const;
};

} // namespace mikrobase

#endif // MIKROBASE_STARTUPCONFIG_H
