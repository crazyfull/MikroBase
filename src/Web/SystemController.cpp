#include "SystemController.h"

#include <chrono>
#include <thread>

#include "App/DatabaseCopier.h"
#include "InputReader.h"
#include "Schema/SchemaMigrator.h"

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
