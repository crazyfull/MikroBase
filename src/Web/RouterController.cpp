#include "RouterController.h"

#include <arpa/inet.h>

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

bool RouterController::ValidAddress(const std::string &address)
{
    struct in_addr parsed;
    return inet_pton(AF_INET, address.c_str(), &parsed) == 1;
}

void RouterController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/routers", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.routers.ListByOwner(call->session->ownerId, [this, call](RepositoryResult<std::vector<Router>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue items = JsonValue::MakeArray();
            for (const Router &item : result.value) {
                JsonValue json = ApiJson::FromRouter(item);
                RouterStats stats;
                stats.routerId = item.id;
                if (m_context.radius)
                    stats = m_context.radius->Stats().Get(item.id);
                JsonValue counters = JsonValue::MakeObject();
                counters.Set("authRequests", stats.authRequests);
                counters.Set("authAccepts", stats.authAccepts);
                counters.Set("authRejects", stats.authRejects);
                counters.Set("acctRequests", stats.acctRequests);
                counters.Set("badRequests", stats.badRequests);
                counters.Set("resetAt", stats.resetAt);
                json.Set("stats", std::move(counters));
                items.Push(std::move(json));
            }
            call->Ok(std::move(items));
        });
    });

    // zero the counters of one router, or of every router of the owner (id "all")
    router.Post("/api/routers/:id/reset-stats", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        const std::string idText = call->Param("id");
        int64_t id = 0;
        const bool all = idText == "all";
        if (!all && !call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.routers.ListByOwner(call->session->ownerId, [this, call, id, all](RepositoryResult<std::vector<Router>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            bool found = all;
            for (const Router &item : result.value) {
                if (all || item.id == id) {
                    found = true;
                    if (m_context.radius)
                        m_context.radius->Stats().Reset(item.id);
                }
            }
            if (!found) {
                call->Fail(404, "No such router");
                return;
            }
            call->Ok(JsonValue::MakeObject());
        });
    });

    router.Post("/api/routers", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        InputReader in(call->body);
        Router item;
        item.ownerId = call->session->ownerId;
        item.name = in.RequiredString("name", 1, 64);
        item.address = in.RequiredString("address", 7, 15);
        item.secret = in.RequiredString("secret", 1, 128);
        item.coaPort = static_cast<int>(in.OptionalInt("coaPort", 3799, 1, 65535));
        item.coaSecret = in.OptionalString("coaSecret", std::string(), 128);
        item.enable = in.OptionalBool("enable", true);
        if (!in.Ok()) {
            call->Fail(400, in.Error());
            return;
        }
        if (!ValidAddress(item.address)) {
            call->Fail(400, "'address' must be an IPv4 address");
            return;
        }
        m_context.routers.Create(item, [this, call, item](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error, "A router with this address already exists");
                return;
            }
            m_context.RoutersChanged();
            JsonValue data = JsonValue::MakeObject();
            data.Set("id", result.value);
            if (item.address == Router::AnyAddress)
                data.Set("warning", "0.0.0.0 accepts RADIUS packets from every address that has no router of its own: use a strong secret");
            call->Ok(std::move(data), 201);
        });
    });

    router.Put("/api/routers/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.routers.FindById(call->session->ownerId, id, [this, call](RepositoryResult<std::optional<Router>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such router");
                return;
            }
            Router item = *found.value;
            InputReader in(call->body);
            if (in.Has("name"))
                item.name = in.RequiredString("name", 1, 64);
            if (in.Has("address"))
                item.address = in.RequiredString("address", 7, 15);
            if (in.Has("secret"))
                item.secret = in.RequiredString("secret", 1, 128);
            item.coaPort = static_cast<int>(in.OptionalInt("coaPort", item.coaPort, 1, 65535));
            item.coaSecret = in.OptionalString("coaSecret", item.coaSecret, 128);
            item.enable = in.OptionalBool("enable", item.enable);
            if (!in.Ok()) {
                call->Fail(400, in.Error());
                return;
            }
            if (!ValidAddress(item.address)) {
                call->Fail(400, "'address' must be an IPv4 address");
                return;
            }
            m_context.routers.Update(item, [this, call](RepositoryResult<int64_t> &&result) {
                if (!result.ok) {
                    ApiErrors::FromRepository(call, result.error, "A router with this address already exists");
                    return;
                }
                m_context.RoutersChanged();
                call->Ok();
            });
        });
    });

    router.Delete("/api/routers/:id", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.routers.Delete(call->session->ownerId, id, [this, call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            if (result.value == 0) {
                call->Fail(404, "No such router");
                return;
            }
            m_context.RoutersChanged();
            call->Ok();
        });
    });
}

} // namespace mikrobase
