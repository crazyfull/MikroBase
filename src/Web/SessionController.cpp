#include "SessionController.h"

#include "ApiErrors.h"
#include "ApiJson.h"

namespace mikrobase {

static int64_t Clamp(int64_t value, int64_t low, int64_t high) { return value < low ? low : (value > high ? high : value); }

static JsonValue ToJson(const std::vector<SessionRecord> &sessions)
{
    JsonValue items = JsonValue::MakeArray();
    for (const SessionRecord &session : sessions)
        items.Push(ApiJson::FromSession(session));
    return items;
}

void SessionController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/sessions/online", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        const int64_t ownerId = call->session->ownerId;
        const int64_t limit = Clamp(call->QueryInt("limit", 100), 1, 1000);
        const int64_t offset = Clamp(call->QueryInt("offset", 0), 0, 1000000000);
        m_context.sessions.CountActiveByOwner(ownerId, [this, call, ownerId, limit, offset](RepositoryResult<int64_t> &&count) {
            if (!count.ok) {
                ApiErrors::FromRepository(call, count.error);
                return;
            }
            const int64_t total = count.value;
            m_context.sessions.ListActiveByOwner(ownerId, limit, offset, [call, total](RepositoryResult<std::vector<SessionRecord>> &&list) {
                if (!list.ok) {
                    ApiErrors::FromRepository(call, list.error);
                    return;
                }
                JsonValue data = JsonValue::MakeObject();
                data.Set("total", total);
                data.Set("items", ToJson(list.value));
                call->Ok(std::move(data));
            });
        });
    });

    router.Get("/api/sessions", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.sessions.ListRecentByOwner(call->session->ownerId, Clamp(call->QueryInt("limit", 100), 1, 1000),
                                             Clamp(call->QueryInt("offset", 0), 0, 1000000000),
                                             [call](RepositoryResult<std::vector<SessionRecord>> &&list) {
                                                 if (!list.ok)
                                                     ApiErrors::FromRepository(call, list.error);
                                                 else
                                                     call->Ok(ToJson(list.value));
                                             });
    });

    router.Post("/api/sessions/:id/disconnect", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_context.sessions.FindById(call->session->ownerId, id, [this, call](RepositoryResult<std::optional<SessionRecord>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value || !found.value->active) {
                call->Fail(404, "No such online session");
                return;
            }
            if (m_context.radius)
                m_context.radius->KillSessionAsync(found.value->routerId, found.value->acctSessionId, "Admin-Reset", found.value->id);
            call->Ok();
        });
    });
}

} // namespace mikrobase
