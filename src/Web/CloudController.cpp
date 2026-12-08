#include "CloudController.h"

#include <thread>

#include "Cloud/CloudService.h"
#include "Schema/SettingKeys.h"

namespace mikrobase {

namespace {

JsonValue JobJson(const CloudJob &job)
{
    JsonValue item = JsonValue::MakeObject();
    item.Set("id", job.id);
    item.Set("action", job.action);
    item.Set("scope", job.scope);
    item.Set("by", job.actorName);
    item.Set("ownerId", job.targetOwnerId);
    item.Set("fileName", job.fileName);
    item.Set("running", job.running);
    item.Set("stage", job.stage);
    item.Set("queuedAt", job.queuedAt);
    return item;
}

bool ValidFolder(const std::string &name)
{
    if (name.empty() || name.size() > 64)
        return false;
    for (unsigned char c : name)
        if (!(std::isalnum(c) || c >= 128 || c == ' ' || c == '.' || c == '_' || c == '-'))
            return false;
    return name.front() != ' ' && name.back() != ' ' && name != "." && name != "..";
}

bool ValidFileId(const std::string &id)
{
    if (id.empty() || id.size() > 128)
        return false;
    for (unsigned char c : id)
        if (!(std::isalnum(c) || c == '-' || c == '_'))
            return false;
    return true;
}

} // namespace

void CloudController::Background(const std::shared_ptr<ApiCall> &call, std::function<void()> work)
{
    if (m_helpers.fetch_add(1) >= 4) {
        --m_helpers;
        call->Fail(429, "The server is busy, try again in a moment");
        return;
    }
    try {
        std::thread([this, call, work = std::move(work)] {
            try {
                work();
            } catch (const std::exception &e) {
                if (!call->Answered())
                    call->Fail(500, "Internal error");
                std::fprintf(stderr, "cloud: %s\n", e.what());
            }
            --m_helpers;
        }).detach();
    } catch (...) {
        --m_helpers;
        call->Fail(500, "Internal error");
    }
}

void CloudController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;
    auto guard = [this](const std::shared_ptr<ApiCall> &call) {
        if (!m_context.cloud || !m_context.system) {
            call->Fail(503, "Cloud backup is not available");
            return false;
        }
        return true;
    };

    router.Get("/api/cloud/status", Access::Owner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            CloudSettings settings;
            std::string error;
            if (!m_context.cloud->LoadSettings(settings, error)) {
                call->Fail(500, "Cannot read the settings");
                return;
            }
            const bool main = call->session->isMain;
            JsonValue data = JsonValue::MakeObject();
            data.Set("configured", settings.Configured());
            data.Set("isMain", main);
            data.Set("minIntervalMinutes", settings.minIntervalMinutes);
            data.Set("keepBackups", settings.keepBackups);
            data.Set("folder", settings.folder);
            JsonValue queue = JsonValue::MakeArray();
            for (const CloudJob &job : m_context.cloud->Queue())
                if (main || job.actorId == call->session->ownerId)
                    queue.Push(JobJson(job));
            data.Set("queue", std::move(queue));
            call->Ok(std::move(data));
        });
    });

    router.Get("/api/cloud/settings", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            CloudSettings s;
            std::string error;
            if (!m_context.cloud->LoadSettings(s, error)) {
                call->Fail(500, "Cannot read the settings");
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("clientId", s.clientId);
            data.Set("clientSecretSet", !s.clientSecret.empty());
            data.Set("refreshTokenSet", !s.refreshToken.empty());
            data.Set("folder", s.folder);
            data.Set("autoEnabled", s.autoEnabled);
            data.Set("autoHours", s.autoHours);
            data.Set("keepBackups", s.keepBackups);
            data.Set("minIntervalMinutes", s.minIntervalMinutes);
            data.Set("historyKeep", s.historyKeep);
            call->Ok(std::move(data));
        });
    });

    router.Put("/api/cloud/settings", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        if (!call->body.IsObject()) {
            call->Fail(400, "A JSON object is required");
            return;
        }
        struct Number { const char *name; const char *key; int64_t minimum; int64_t maximum; };
        static const Number numbers[] = {
            {"autoHours", SettingKeys::CloudAutoHours, 1, 8760},
            {"keepBackups", SettingKeys::CloudKeepBackups, 1, 1000},
            {"minIntervalMinutes", SettingKeys::CloudMinIntervalMinutes, 0, 100000},
            {"historyKeep", SettingKeys::CloudHistoryKeep, 10, 100000},
        };
        std::vector<std::pair<std::string, std::string>> changes;
        for (const auto &member : call->body.Members()) {
            const std::string &key = member.first;
            const JsonValue &value = member.second;
            if (key == "clientId" || key == "clientSecret" || key == "refreshToken") {
                if (!value.IsString() || value.AsString().size() > 2048) {
                    call->Fail(400, "'" + key + "' must be text");
                    return;
                }
                // the secrets stay as they are unless a new value is sent
                if (key != "clientId" && value.AsString().empty())
                    continue;
                changes.emplace_back(key == "clientId" ? SettingKeys::CloudClientId : key == "clientSecret" ? SettingKeys::CloudClientSecret
                                                                                                               : SettingKeys::CloudRefreshToken,
                                     value.AsString());
            } else if (key == "folder") {
                if (!value.IsString() || !ValidFolder(value.AsString())) {
                    call->Fail(400, "The folder name must be 1 to 64 letters, digits, spaces, dots, dashes or underscores");
                    return;
                }
                changes.emplace_back(SettingKeys::CloudFolder, value.AsString());
            } else if (key == "autoEnabled") {
                changes.emplace_back(SettingKeys::CloudAutoEnabled, value.AsBool() ? "1" : "0");
            } else {
                bool found = false;
                for (const Number &n : numbers) {
                    if (key != n.name)
                        continue;
                    found = true;
                    if (!value.IsInt() || value.AsInt() < n.minimum || value.AsInt() > n.maximum) {
                        call->Fail(400, "'" + key + "' must be a whole number from " + std::to_string(n.minimum) + " to " + std::to_string(n.maximum));
                        return;
                    }
                    changes.emplace_back(n.key, std::to_string(value.AsInt()));
                }
                if (!found) {
                    call->Fail(400, "Unknown setting '" + key + "'");
                    return;
                }
            }
        }
        if (changes.empty()) {
            call->Fail(400, "Nothing to change");
            return;
        }
        Background(call, [this, call, changes] {
            std::vector<DatabaseStatement> statements;
            for (const auto &change : changes) {
                statements.emplace_back("DELETE FROM settings WHERE name = ?", std::vector<DatabaseValue>{change.first});
                statements.emplace_back("INSERT INTO settings (name, value) VALUES (?, ?)", std::vector<DatabaseValue>{change.first, change.second});
            }
            DatabaseResult result = m_context.system->CurrentDatabase().ExecuteTransaction(std::move(statements));
            if (!result.Ok()) {
                std::fprintf(stderr, "cloud: cannot save the settings: %s\n", result.Error().c_str());
                call->Fail(500, "Cannot save the settings");
                return;
            }
            m_context.cloud->SettingsChanged();
            call->Ok(JsonValue::MakeObject());
        });
    });

    // The recovery key: everything the Cloud page needs to reach the backups again on a NEW server. It lives in the
    // database, so it cannot be fetched from a backup: the main owner keeps a copy somewhere safe (it holds the secrets).
    router.Get("/api/cloud/recovery", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            CloudSettings s;
            std::string error;
            if (!m_context.cloud->LoadSettings(s, error) || s.clientId.empty() || s.clientSecret.empty()) {
                call->Fail(409, "Google is not set up yet: there is nothing to keep");
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("mikrobase", "cloud-recovery");
            data.Set("version", 1);
            data.Set("clientId", s.clientId);
            data.Set("clientSecret", s.clientSecret);
            data.Set("refreshToken", s.refreshToken);
            data.Set("folder", s.folder);
            call->Ok(std::move(data));
        });
    });

    router.Post("/api/cloud/recovery", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        const JsonValue &kit = call->body;
        if (!kit.IsObject() || !kit.Has("mikrobase") || kit.Get("mikrobase").AsString() != "cloud-recovery" || !kit.Has("clientId") ||
            !kit.Has("clientSecret")) {
            call->Fail(400, "This is not a MikroBase recovery key");
            return;
        }
        const std::string clientId = kit.Get("clientId").AsString(), secret = kit.Get("clientSecret").AsString();
        const std::string token = kit.Has("refreshToken") ? kit.Get("refreshToken").AsString() : "";
        const std::string folder = kit.Has("folder") ? kit.Get("folder").AsString() : "default";
        if (clientId.empty() || secret.empty() || clientId.size() > 2048 || secret.size() > 2048 || token.size() > 2048 || !ValidFolder(folder)) {
            call->Fail(400, "The recovery key is not valid");
            return;
        }
        Background(call, [this, call, clientId, secret, token, folder] {
            std::vector<DatabaseStatement> statements;
            const std::pair<const char *, std::string> values[] = {{SettingKeys::CloudClientId, clientId},
                                                                   {SettingKeys::CloudClientSecret, secret},
                                                                   {SettingKeys::CloudRefreshToken, token},
                                                                   {SettingKeys::CloudFolder, folder}};
            for (const auto &v : values) {
                statements.emplace_back("DELETE FROM settings WHERE name = ?", std::vector<DatabaseValue>{std::string(v.first)});
                statements.emplace_back("INSERT INTO settings (name, value) VALUES (?, ?)", std::vector<DatabaseValue>{std::string(v.first), v.second});
            }
            DatabaseResult result = m_context.system->CurrentDatabase().ExecuteTransaction(std::move(statements));
            if (!result.Ok()) {
                call->Fail(500, "Cannot save the recovery key");
                return;
            }
            m_context.cloud->SettingsChanged();
            call->Ok(JsonValue::MakeObject());
        });
    });

    // "Connect to Google": start -> the person opens the link and types the code -> poll until it is done
    router.Post("/api/cloud/auth/start", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            GoogleDeviceAuth auth;
            std::string error;
            if (!m_context.cloud->AuthStart(auth, error)) {
                call->Fail(502, error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("deviceCode", auth.deviceCode);
            data.Set("userCode", auth.userCode);
            data.Set("verificationUrl", auth.verificationUrl);
            data.Set("interval", auth.intervalSeconds);
            data.Set("expiresIn", auth.expiresInSeconds);
            call->Ok(std::move(data));
        });
    });

    router.Post("/api/cloud/auth/poll", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        const std::string deviceCode = call->body.IsObject() ? call->body.Get("deviceCode").AsString() : std::string();
        if (deviceCode.empty() || deviceCode.size() > 512) {
            call->Fail(400, "deviceCode is required");
            return;
        }
        Background(call, [this, call, deviceCode] {
            GoogleDevicePoll poll = m_context.cloud->AuthPoll(deviceCode);
            JsonValue data = JsonValue::MakeObject();
            static const char *names[] = {"pending", "done", "denied", "expired", "failed"};
            data.Set("status", names[poll.status]);
            data.Set("message", poll.error);
            call->Ok(std::move(data));
        });
    });

    router.Get("/api/cloud/quota", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            CloudQuota quota;
            std::string error;
            if (!m_context.cloud->Quota(quota, error)) {
                call->Fail(502, error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("used", quota.used);
            data.Set("limit", quota.limit);
            call->Ok(std::move(data));
        });
    });

    router.Get("/api/cloud/backups", Access::Owner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            std::vector<CloudFile> files;
            std::string error;
            if (!m_context.cloud->List(files, error)) {
                call->Fail(502, error);
                return;
            }
            const bool main = call->session->isMain;
            JsonValue list = JsonValue::MakeArray();
            for (const CloudFile &file : files) {
                if (!main && !(file.scope == "full" || (file.scope == "owner" && file.ownerId == call->session->ownerId)))
                    continue;
                JsonValue item = JsonValue::MakeObject();
                item.Set("id", file.id);
                item.Set("name", file.name);
                item.Set("size", file.size);
                item.Set("createdAt", file.createdAt);
                item.Set("scope", file.scope);
                item.Set("ownerId", file.ownerId);
                item.Set("ownerName", file.ownerName);
                item.Set("createdBy", file.createdBy);
                list.Push(std::move(item));
            }
            call->Ok(std::move(list));
        });
    });

    router.Post("/api/cloud/backups", Access::Owner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        const bool main = call->session->isMain;
        std::string scope = main ? "full" : "owner";
        int64_t target = call->session->ownerId;
        if (call->body.IsObject()) {
            if (call->body.Has("scope")) {
                scope = call->body.Get("scope").AsString();
                if (!main && scope != "owner") {
                    call->Fail(403, "You can back up your own data only");
                    return;
                }
            }
            if (main && call->body.Has("ownerId"))
                target = call->body.Get("ownerId").AsInt();
        }
        Background(call, [this, call, scope, target, main] {
            int64_t jobId = 0;
            std::string error;
            int status = 0;
            if (!m_context.cloud->EnqueueBackup(scope, target, call->session->ownerId, call->session->username, main, jobId, error, status)) {
                call->Fail(status, error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("jobId", jobId);
            call->Ok(std::move(data), 202);
        });
    });

    router.Post("/api/cloud/backups/:id/restore", Access::Owner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        const std::string fileId = call->Param("id");
        if (!ValidFileId(fileId)) {
            call->Fail(400, "Invalid backup id");
            return;
        }
        const bool main = call->session->isMain;
        int64_t target = 0;                 // 0: what the file holds (full: everything)
        if (call->body.IsObject() && call->body.Has("ownerId"))
            target = call->body.Get("ownerId").AsInt();
        // a member never restores everything: its own part of any backup
        if (!main)
            target = call->session->ownerId;
        Background(call, [this, call, fileId, target, main] {
            std::vector<CloudFile> files;
            std::string error;
            if (!m_context.cloud->List(files, error)) {
                call->Fail(502, error);
                return;
            }
            for (const CloudFile &file : files) {
                if (file.id != fileId)
                    continue;
                int64_t jobId = 0;
                int status = 0;
                if (!m_context.cloud->EnqueueRestore(file, target, call->session->ownerId, call->session->username, main, jobId, error, status)) {
                    call->Fail(status, error);
                    return;
                }
                JsonValue data = JsonValue::MakeObject();
                data.Set("jobId", jobId);
                call->Ok(std::move(data), 202);
                return;
            }
            call->Fail(404, "This backup does not exist (any more)");
        });
    });

    router.Delete("/api/cloud/backups/:id", Access::MainOwner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        const std::string fileId = call->Param("id");
        if (!ValidFileId(fileId)) {
            call->Fail(400, "Invalid backup id");
            return;
        }
        Background(call, [this, call, fileId] {
            std::string error;
            if (!m_context.cloud->Delete(fileId, error)) {
                call->Fail(502, error);
                return;
            }
            call->Ok(JsonValue::MakeObject());
        });
    });

    router.Get("/api/cloud/history", Access::Owner, [this, guard](const std::shared_ptr<ApiCall> &call) {
        if (!guard(call))
            return;
        Background(call, [this, call] {
            std::vector<CloudLogEntry> rows;
            std::string error;
            const int64_t scopeOwner = call->session->isMain ? 0 : call->session->ownerId;
            if (!m_context.cloud->History(scopeOwner, static_cast<int>(call->QueryInt("limit", 100)), rows, error)) {
                call->Fail(500, "Cannot read the history");
                return;
            }
            JsonValue list = JsonValue::MakeArray();
            for (const CloudLogEntry &e : rows) {
                JsonValue item = JsonValue::MakeObject();
                item.Set("id", e.id);
                item.Set("at", e.at);
                item.Set("by", e.ownerName);
                item.Set("action", e.action);
                item.Set("scope", e.scope);
                item.Set("fileName", e.fileName);
                item.Set("success", e.success);
                item.Set("message", e.message);
                item.Set("seconds", e.seconds);
                item.Set("size", e.sizeBytes);
                list.Push(std::move(item));
            }
            call->Ok(std::move(list));
        });
    });
}

} // namespace mikrobase
