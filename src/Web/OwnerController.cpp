#include "OwnerController.h"

#include "ApiErrors.h"
#include "ApiJson.h"
#include "InputReader.h"

namespace mikrobase {

void OwnerController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/owners", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.owners.List([call](RepositoryResult<std::vector<Owner>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue items = JsonValue::MakeArray();
            for (const Owner &owner : result.value)
                items.Push(ApiJson::FromOwner(owner));
            call->Ok(std::move(items));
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
                    m_context.ownerTokens.RemoveOwner(id);
                call->Ok();
            });
        });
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
            m_context.ownerTokens.RemoveOwner(id);
            m_context.RoutersChanged();      // its routers are gone
            call->Ok();
        });
    });
}

} // namespace mikrobase
