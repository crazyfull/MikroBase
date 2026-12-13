#include "OwnerController.h"

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

void OwnerController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/owners", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.owners.List([this, call](RepositoryResult<std::vector<Owner>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            auto owners = std::make_shared<std::vector<Owner>>(std::move(result.value));
            m_context.owners.ListSites([call, owners](RepositoryResult<std::vector<OwnerSite>> &&sites) {
                if (!sites.ok) {
                    ApiErrors::FromRepository(call, sites.error);
                    return;
                }
                JsonValue items = JsonValue::MakeArray();
                for (const Owner &owner : *owners) {
                    JsonValue item = ApiJson::FromOwner(owner);
                    std::vector<OwnerSite> own;
                    for (const OwnerSite &site : sites.value)
                        if (site.ownerId == owner.id)
                            own.push_back(site);
                    item.Set("sites", ApiJson::SitesOf(own).Get("sites"));
                    items.Push(std::move(item));
                }
                call->Ok(std::move(items));
            });
        });
    });

    router.Post("/api/owners", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        InputReader in(call->body);
        const std::string username = in.RequiredString("username", 1, 64);
        const std::string password = in.RequiredString("password", 6, 256);
        const std::string name = in.OptionalString("name", username, 128);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        m_context.owners.Create(username, password, name, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error, "This username is taken");
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("id", result.value);
            call->Ok(std::move(data), 201);
        });
    });

    router.Put("/api/owners/:id", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.owners.FindById(id, [this, call, id](RepositoryResult<std::optional<Owner>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such owner");
                return;
            }
            InputReader in(call->body);
            const std::string name = in.OptionalString("name", found.value->name, 128);
            const bool enable = in.OptionalBool("enable", found.value->enable);
            if (!in.Ok()) {
                call->Fail(400, in.Error());
                return;
            }
            if (found.value->isMain && !enable) {
                call->Fail(400, "The main owner cannot be disabled");
                return;
            }
            m_context.owners.Update(id, name, enable, [this, call, id, enable](RepositoryResult<int64_t> &&result) {
                if (!result.ok) {
                    ApiErrors::FromRepository(call, result.error);
                    return;
                }
                if (!enable)
                    m_context.OwnerStopped(id, "Admin-Reset");
                else
                    m_context.routers.Reload([this](RepositoryResult<int64_t> &&) { m_context.RoutersChanged(); });
                call->Ok();
            });
        });
    });

    // the addresses of the panels: every owner changes its own, the main owner those of all
    router.Get("/api/me/sites", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { GetSites(call, call->session->ownerId); });
    router.Put("/api/me/sites", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { PutSites(call, call->session->ownerId); });
    // Traffic per member and 30-day period. Everybody sees their own; only the main owner resets or deletes.
    auto trafficList = [this](const std::shared_ptr<ApiCall> &call, int64_t ownerId) {
        m_context.owners.ListTraffic(ownerId, [call](RepositoryResult<std::vector<TrafficPeriod>> &&list) {
            if (!list.ok) {
                ApiErrors::FromRepository(call, list.error);
                return;
            }
            const int64_t now = static_cast<int64_t>(std::time(nullptr));
            JsonValue rows = JsonValue::MakeArray();
            for (const TrafficPeriod &period : list.value)
                rows.Push(ApiJson::FromTraffic(period, now));
            call->Ok(std::move(rows));
        });
    };
    router.Get("/api/me/traffic", Access::Owner, [trafficList](const std::shared_ptr<ApiCall> &call) {
        trafficList(call, call->session->ownerId);
    });
    router.Get("/api/owners/:id/traffic", Access::MainOwner, [trafficList](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        trafficList(call, id);
    });
    router.Post("/api/owners/:id/traffic/reset", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.owners.ResetTraffic(id, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok)
                ApiErrors::FromRepository(call, result.error);
            else if (result.value == 0)
                call->Fail(404, "This member has no traffic period yet");
            else
                call->Ok();
        });
    });
    router.Delete("/api/owners/:id/traffic/:rowId", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0, rowId = 0;
        if (!call->ParamInt("id", id) || !call->ParamInt("rowId", rowId)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.owners.DeleteTraffic(id, rowId, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok)
                ApiErrors::FromRepository(call, result.error);
            else if (result.value == 0)
                call->Fail(404, "No such old period (the current period cannot be deleted, reset it instead)");
            else
                call->Ok();
        });
    });

    // clean-up of users whose profiles all expired long ago: the automatic number of days and a manual run
    router.Get("/api/me/cleanup", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.owners.FindById(call->session->ownerId, [call](RepositoryResult<std::optional<Owner>> &&found) {
            if (!found.ok || !found.value) {
                call->Fail(404, "No such owner");
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set("days", found.value->cleanDays);
            call->Ok(std::move(data));
        });
    });
    router.Put("/api/me/cleanup", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        InputReader in(call->body);
        const int64_t days = in.RequiredInt("days", 0, 3650);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        m_context.owners.SetCleanDays(call->session->ownerId, days, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            call->Ok();
        });
    });
    router.Post("/api/me/cleanup/run", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        InputReader in(call->body);
        const int64_t days = in.RequiredInt("days", 1, 3650);
        const bool dryRun = in.OptionalBool("dryRun", false);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        auto done = [call, dryRun](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            data.Set(dryRun ? "count" : "deleted", result.value);
            call->Ok(std::move(data));
        };
        if (dryRun)
            m_context.users.CountExpiredUsers(call->session->ownerId, days, std::move(done));
        else
            m_context.users.DeleteExpiredUsers(call->session->ownerId, days, std::move(done));
    });
    router.Get("/api/owners/:id/sites", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        GetSites(call, id);
    });
    router.Put("/api/owners/:id/sites", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        PutSites(call, id);
    });

    router.Post("/api/owners/:id/password", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        InputReader in(call->body);
        const std::string fresh = in.RequiredString("newPassword", 6, 256);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        m_context.owners.ChangePassword(id, fresh, [this, call, id](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            if (result.value == 0) {
                call->Fail(404, "No such owner");
                return;
            }
            m_context.ownerTokens.RemoveOwner(id, id == call->session->ownerId ? call->token : std::string());
            call->Ok();
        });
    });

    router.Delete("/api/owners/:id", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        if (id == call->session->ownerId) {
            call->Fail(400, "You cannot delete yourself");
            return;
        }
        m_context.owners.Delete(id, [this, call, id](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            if (result.value == 0) {
                call->Fail(404, "No such owner (or it is the main owner)");
                return;
            }
            m_context.OwnerStopped(id, "Admin-Reset");   // its routers are gone, its users go offline
            m_context.RefreshSites([call] { call->Ok(); });
        });
    });
}

void OwnerController::GetSites(const std::shared_ptr<ApiCall> &call, int64_t ownerId)
{
    m_context.owners.FindById(ownerId, [this, call, ownerId](RepositoryResult<std::optional<Owner>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(404, "No such owner");
            return;
        }
        m_context.owners.ListSites([call, ownerId](RepositoryResult<std::vector<OwnerSite>> &&sites) {
            if (!sites.ok) {
                ApiErrors::FromRepository(call, sites.error);
                return;
            }
            std::vector<OwnerSite> own;
            for (const OwnerSite &site : sites.value)
                if (site.ownerId == ownerId)
                    own.push_back(site);
            call->Ok(ApiJson::SitesOf(own));
        });
    });
}

// Body: {"sites": [{"kind": "panel"|"portal", "host": "...", "path": "..."}]} - the whole list of the owner is replaced
// (an empty list = the default addresses). The old four fields panelHost / panelPath / portalHost / portalPath are
// still accepted and mean one panel and one portal address.
void OwnerController::PutSites(const std::shared_ptr<ApiCall> &call, int64_t ownerId)
{
    constexpr size_t kMaxSites = 30;
    std::vector<OwnerSite> wanted;
    std::string error;

    auto add = [&](const std::string &kind, const std::string &host, const std::string &path) {
        if (!error.empty())
            return;
        OwnerSite site;
        site.ownerId = ownerId;
        site.kind = kind;
        site.host = SiteTable::NormalizeHost(host, error);
        if (error.empty())
            site.path = SiteTable::NormalizePath(path, error);
        if (error.empty() && (!site.host.empty() || !site.path.empty()))
            wanted.push_back(std::move(site));
    };

    const JsonValue *list = call->body.Has("sites") ? &call->body.Get("sites") : nullptr;
    if (list) {
        if (!list->IsArray() || list->Size() > kMaxSites) {
            call->Fail(400, "'sites' must be a list of at most 30 addresses");
            return;
        }
        for (size_t i = 0; i < list->Size() && error.empty(); ++i) {
            const JsonValue &item = list->At(i);
            InputReader in(item);
            const std::string kind = in.RequiredString("kind", 1, 10);
            const std::string host = in.OptionalString("host", std::string(), 253);
            const std::string path = in.OptionalString("path", std::string(), 100);
            if (!in.Ok()) {
                call->Fail(400, in.Error());
                return;
            }
            if (kind != "panel" && kind != "portal") {
                call->Fail(400, "'kind' must be 'panel' or 'portal'");
                return;
            }
            add(kind, host, path);
        }
    } else {
        InputReader in(call->body);
        const std::string panelHost = in.OptionalString("panelHost", std::string(), 253);
        const std::string panelPath = in.OptionalString("panelPath", std::string(), 100);
        const std::string portalHost = in.OptionalString("portalHost", std::string(), 253);
        const std::string portalPath = in.OptionalString("portalPath", std::string(), 100);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        add("panel", panelHost, panelPath);
        add("portal", portalHost, portalPath);
    }
    if (!error.empty()) {
        call->Fail(400, error);
        return;
    }
    error = m_context.sites.Check(ownerId, wanted);
    if (!error.empty()) {
        call->Fail(409, error);
        return;
    }
    m_context.owners.FindById(ownerId, [this, call, ownerId, wanted](RepositoryResult<std::optional<Owner>> &&found) {
        if (!found.ok) {
            ApiErrors::FromRepository(call, found.error);
            return;
        }
        if (!found.value) {
            call->Fail(404, "No such owner");
            return;
        }
        m_context.owners.ReplaceSites(ownerId, wanted, [this, call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                // the unique key of the table: another request took the address in the meantime
                ApiErrors::FromRepository(call, result.error, "This address is already used by another owner");
                return;
            }
            m_context.RefreshSites([call] { call->Ok(); });
        });
    });
}

} // namespace mikrobase
