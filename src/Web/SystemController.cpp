#include "SystemController.h"
#include "CertificateGenerator.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include <thread>

#include "App/DatabaseCopier.h"
#include "InputReader.h"
#include "Schema/SchemaMigrator.h"
#include "Schema/SettingKeys.h"

namespace mikrobase {

namespace {

// "host=10.0.0.5 port=5432 dbname=x user=y password=z" -> "10.0.0.5" (the password is never sent to the browser)
std::string HostOf(const std::string &connection)
{
    const size_t at = connection.find("host=");
    if (at == std::string::npos)
        return std::string();
    const size_t start = at + 5;
    return connection.substr(start, connection.find(' ', start) - start);
}

} // namespace

void SystemController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/system/database", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.system) {
            call->Fail(503, "Not available");
            return;
        }
        const StartupConfig &config = m_context.system->Config();
        JsonValue data = JsonValue::MakeObject();
        data.Set("type", config.database.type == DatabaseType::Postgres ? "postgres" : "sqlite");
        data.Set("sqlitePath", config.database.sqlitePath);
        data.Set("postgresHost", config.database.type == DatabaseType::Postgres ? HostOf(config.database.postgresConnectionString) : std::string());
        call->Ok(std::move(data));
    });

    router.Post("/api/system/database", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &c) { Switch(c); });
    router.Get("/api/system/https", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &c) { GetHttps(c); });
    router.Put("/api/system/https", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &c) { PutHttps(c); });
    // a new self-signed certificate and key as text (nothing is stored until the HTTPS settings are saved)
    router.Post("/api/system/https/generate", Access::MainOwner, [](const std::shared_ptr<ApiCall> &call) {
        InputReader in(call->body);
        const std::string host = in.OptionalString("host", "localhost", 253);
        const int64_t days = in.OptionalInt("days", 3650, 1, 36500);
        std::string cert, key, error;
        if (!GenerateSelfSignedCertificate(host, static_cast<int>(days), cert, key, error)) {
            call->Fail(400, error);
            return;
        }
        JsonValue data = JsonValue::MakeObject();
        data.Set("certPem", cert);
        data.Set("keyPem", key);
        call->Ok(std::move(data));
    });
    router.Post("/api/system/restart", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.system) {
            call->Fail(503, "Not available");
            return;
        }
        SystemControl *system = m_context.system;
        call->Ok(JsonValue::MakeObject());
        std::thread([system] {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            system->Restart();
        }).detach();
    });
}

void SystemController::GetHttps(const std::shared_ptr<ApiCall> &call)
{
    if (!m_context.system) {
        call->Fail(503, "Not available");
        return;
    }
    const StartupConfig &config = m_context.system->Config();
    JsonValue data = JsonValue::MakeObject();
    data.Set("enabled", config.httpsEnabled);
    data.Set("port", static_cast<int64_t>(config.httpsPort));
    data.Set("forceHttps", config.forceHttps);
    data.Set("mode", config.tlsCert.empty() ? "selfsigned" : "custom");
    data.Set("certPath", config.tlsCert);
    data.Set("keyPath", config.tlsKey);
    call->Ok(std::move(data));
}

void SystemController::PutHttps(const std::shared_ptr<ApiCall> &call)
{
    SystemControl *system = m_context.system;
    if (!system) {
        call->Fail(503, "Not available");
        return;
    }
    StartupConfig target = system->Config();
    InputReader in(call->body);
    target.httpsEnabled = in.OptionalBool("enabled", target.httpsEnabled);
    target.forceHttps = in.OptionalBool("forceHttps", target.forceHttps);
    const std::string mode = in.OptionalString("mode", target.tlsCert.empty() ? "selfsigned" : "custom", 16);
    const std::string certPath = in.OptionalString("certPath", target.tlsCert, 512);
    const std::string keyPath = in.OptionalString("keyPath", target.tlsKey, 512);
    const std::string certPem = in.OptionalMultilineString("certPem", std::string(), 64 * 1024);
    const std::string keyPem = in.OptionalMultilineString("keyPem", std::string(), 64 * 1024);
    int64_t port = in.OptionalInt("port", static_cast<int64_t>(target.httpsPort), 1, 65535);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }
    target.httpsPort = static_cast<unsigned>(port);
    if (target.forceHttps && !target.httpsEnabled) {
        call->Fail(400, "Force HTTPS needs HTTPS to be enabled");
        return;
    }

    if (mode == "selfsigned") {
        target.tlsCert.clear();
        target.tlsKey.clear();
    } else if (mode == "custom") {
        std::string cert = certPath, key = keyPath;
        if (!certPem.empty() || !keyPem.empty()) {
            if (certPem.find("-----BEGIN CERTIFICATE-----") == std::string::npos || keyPem.find("-----BEGIN") == std::string::npos ||
                keyPem.find("PRIVATE KEY-----") == std::string::npos) {
                call->Fail(400, "The pasted certificate and private key must both be PEM text");
                return;
            }
            const std::string dir = system->ConfigDirectory() + "/tls";
            mkdir(dir.c_str(), 0700);
            cert = dir + "/cert.pem";
            key = dir + "/key.pem";
            auto write = [](const std::string &path, const std::string &text, mode_t perm) {
                const std::string tmp = path + ".tmp";
                {
                    std::ofstream file(tmp, std::ios::trunc);
                    if (!file)
                        return false;
                    chmod(tmp.c_str(), perm);
                    file << text;
                    if (!file.good())
                        return false;
                }
                return std::rename(tmp.c_str(), path.c_str()) == 0;
            };
            if (!write(cert, certPem, 0644) || !write(key, keyPem, 0600)) {
                call->Fail(500, "Cannot store the certificate below " + dir);
                return;
            }
        } else {
            if (cert.empty() || key.empty()) {
                call->Fail(400, "Give the certificate and the private key (paths or pasted text)");
                return;
            }
            if (access(cert.c_str(), R_OK) != 0 || access(key.c_str(), R_OK) != 0) {
                call->Fail(400, "The certificate or key file cannot be read by MikroBase");
                return;
            }
        }
        target.tlsCert = cert;
        target.tlsKey = key;
    } else {
        call->Fail(400, "mode must be selfsigned or custom");
        return;
    }

    // the plain web port must not be the same
    m_context.settings.Get(SettingKeys::WebPort, [this, call, system, target](RepositoryResult<std::optional<std::string>> &&web) {
        if (web.ok && web.value && target.httpsEnabled && std::to_string(target.httpsPort) == *web.value) {
            call->Fail(400, "The HTTPS port must differ from the HTTP port");
            return;
        }
        std::string error;
        if (!system->SaveConfig(target, error)) {
            call->Fail(500, "Cannot write the configuration file: " + error);
            return;
        }
        JsonValue data = JsonValue::MakeObject();
        data.Set("restartRequired", true);
        call->Ok(std::move(data));
    });
}

void SystemController::Switch(const std::shared_ptr<ApiCall> &call)
{
    SystemControl *system = m_context.system;
    if (!system) {
        call->Fail(503, "Not available");
        return;
    }
    InputReader in(call->body);
    const std::string type = in.RequiredString("type", 1, 16);
    const std::string sqlitePath = in.OptionalString("sqlitePath", std::string(), 512);
    const std::string connection = in.OptionalString("connection", std::string(), 1024);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return;
    }

    StartupConfig target = system->Config();
    if (type == "sqlite") {
        if (sqlitePath.empty()) {
            call->Fail(400, "sqlitePath is required");
            return;
        }
        target.database.type = DatabaseType::Sqlite;
        target.database.sqlitePath = sqlitePath;
    } else if (type == "postgres") {
        if (connection.empty()) {
            call->Fail(400, "connection is required, for example: host=127.0.0.1 port=5432 dbname=mikrobase user=mikrobase password=...");
            return;
        }
        target.database.type = DatabaseType::Postgres;
        target.database.postgresConnectionString = connection;
    } else {
        call->Fail(400, "type must be sqlite or postgres");
        return;
    }
    const StartupConfig &current = system->Config();
    if (target.database.type == current.database.type &&
        (target.database.type == DatabaseType::Sqlite ? target.database.sqlitePath == current.database.sqlitePath
                                                       : target.database.postgresConnectionString == current.database.postgresConnectionString)) {
        call->Fail(400, "This is the database MikroBase already uses");
        return;
    }
    if (m_switching.exchange(true)) {
        call->Fail(409, "A switch is already running");
        return;
    }

    // a long, blocking job (connect, create the tables, copy the rows): not on the web thread
    std::thread([this, call, system, target]() {
        auto finish = [&](int status, const std::string &message) {
            m_switching = false;
            call->Fail(status, message);
        };
        std::string error;
        Database other;
        if (!other.Open(target.database, error)) {
            finish(400, "Cannot open the target database: " + error);
            return;
        }
        SchemaMigrator migrator(other);
        if (!migrator.Migrate(error)) {
            finish(400, "Cannot prepare the target database: " + error);
            return;
        }
        if (!DatabaseCopier::IsEmpty(other, error)) {
            finish(409, error);
            return;
        }

        system->maintenance = true;
        system->Quiesce();
        const bool copied = DatabaseCopier::Copy(system->CurrentDatabase(), other, error);
        other.Close();
        if (!copied) {
            system->Resume();
            system->maintenance = false;
            finish(500, "Copying failed, nothing was changed: " + error);
            return;
        }
        if (!system->SaveConfig(target, error)) {
            system->Resume();
            system->maintenance = false;
            finish(500, "The data was copied but the configuration file could not be written: " + error);
            return;
        }
        JsonValue data = JsonValue::MakeObject();
        data.Set("restarting", true);
        call->Ok(std::move(data));
        std::this_thread::sleep_for(std::chrono::milliseconds(500));      // let the answer leave
        system->Restart();
    }).detach();
}

} // namespace mikrobase
