#ifndef MIKROBASE_OWNERAUTHCONTROLLER_H
#define MIKROBASE_OWNERAUTHCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// Owner panel: sign in / out, who am I, change own password.
//   POST /api/login          {username, password}
//   POST /api/logout
//   GET  /api/me
//   POST /api/me/password    {currentPassword, newPassword}
class OwnerAuthController
{
public:
    explicit OwnerAuthController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    void Login(const std::shared_ptr<ApiCall> &call);
    void Logout(const std::shared_ptr<ApiCall> &call);
    void Me(const std::shared_ptr<ApiCall> &call);
    void ChangePassword(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_OWNERAUTHCONTROLLER_H
