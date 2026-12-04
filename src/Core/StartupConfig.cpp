#include "StartupConfig.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace mikrobase {

namespace {

std::string Trim(const std::string &text)
{
    const char *space = " \t\r\n";
    size_t begin = text.find_first_not_of(space);
    if (begin == std::string::npos)
        return std::string();
    return text.substr(begin, text.find_last_not_of(space) - begin + 1);
}

bool ParsePort(const std::string &value, unsigned &port)
{
    char *end = nullptr;
    unsigned long number = std::strtoul(value.c_str(), &end, 10);
    if (value.empty() || *end != '\0' || number > 65535)
        return false;
    port = static_cast<unsigned>(number);
    return true;
}

} // namespace

bool StartupConfig::Load(const std::string &path, std::string &error)
{
    std::ifstream file(path);
    if (!file)
        return true;
    std::string line;
    int lineNumber = 0;
    bool sawPort = false, sawEnabled = false;
    while (std::getline(file, line)) {
        ++lineNumber;
        line = Trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            error = path + ":" + std::to_string(lineNumber) + ": expected 'key = value'";
            return false;
        }
        std::string key = Trim(line.substr(0, eq));
        std::string value = Trim(line.substr(eq + 1));
        if (key == "db.type") {
            if (value == "sqlite")
                database.type = DatabaseType::Sqlite;
            else if (value == "postgres" || value == "postgresql")
                database.type = DatabaseType::Postgres;
            else {
                error = path + ":" + std::to_string(lineNumber) + ": db.type must be sqlite or postgres";
                return false;
            }
        } else if (key == "db.sqlite_path") {
            database.sqlitePath = value;
        } else if (key == "db.postgres") {
            database.postgresConnectionString = value;
        } else if (key == "listen") {
            listenIp = value;
        } else if (key == "tls.cert") {
            tlsCert = value;
        } else if (key == "tls.key") {
            tlsKey = value;
        } else if (key == "web.https_port") {
            unsigned port = 0;
            if (!ParsePort(value, port)) {
                error = path + ":" + std::to_string(lineNumber) + ": invalid port";
                return false;
            }
            httpsPort = port == 0 ? 8443 : port;
            sawPort = port != 0;
        } else if (key == "web.https_enabled") {
            httpsEnabled = value == "true" || value == "1" || value == "yes";
            sawEnabled = true;
        } else if (key == "web.force_https") {
            forceHttps = value == "true" || value == "1" || value == "yes";
        } else if (key == "ui.admin_dir") {
            uiAdminDir = value;
        } else if (key == "ui.user_dir") {
            uiUserDir = value;
        } else {
            error = path + ":" + std::to_string(lineNumber) + ": unknown key '" + key + "'";
            return false;
        }
    }
    if (!sawEnabled && sawPort)       // an older file: a port meant "on"
        httpsEnabled = true;
    return true;
}

bool StartupConfig::Save(const std::string &path, std::string &error) const
{
    std::ostringstream out;
    out << "# MikroBase start-up configuration\n"
        << "db.type = " << (database.type == DatabaseType::Postgres ? "postgres" : "sqlite") << "\n"
        << "db.sqlite_path = " << database.sqlitePath << "\n"
        << "db.postgres = " << database.postgresConnectionString << "\n"
        << "listen = " << listenIp << "\n"
        << "web.https_enabled = " << (httpsEnabled ? "true" : "false") << "\n"
        << "web.https_port = " << httpsPort << "\n"
        << "web.force_https = " << (forceHttps ? "true" : "false") << "\n"
        << "tls.cert = " << tlsCert << "\n"
        << "tls.key = " << tlsKey << "\n"
        << "ui.admin_dir = " << uiAdminDir << "\n"
        << "ui.user_dir = " << uiUserDir << "\n";
    // the file may hold a database password: owner only, written through a temporary file
    const std::string tmp = path + ".tmp";
    {
        std::ofstream file(tmp, std::ios::trunc);
        if (!file) {
            error = "cannot write " + tmp;
            return false;
        }
        chmod(tmp.c_str(), 0600);
        file << out.str();
        if (!file.good()) {
            error = "cannot write " + tmp;
            return false;
        }
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        error = "cannot replace " + path;
        return false;
    }
    return true;
}

} // namespace mikrobase
