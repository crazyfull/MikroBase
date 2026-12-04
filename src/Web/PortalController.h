#ifndef MIKROBASE_PORTALCONTROLLER_H
#define MIKROBASE_PORTALCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// The end user portal (its own server and address). A customer signs in with its own username and password and
// sees its account, what is left of download / upload / time, its sessions, and can change its password.
//   POST /api/login      {username, password, seller?}
//   POST /api/logout
//   GET  /api/me         account, profiles with what is left, online sessions
//   POST /api/password   {currentPassword, newPassword}
//   GET  /api/sessions?limit=
// Usernames are unique per seller only: when two sellers have the same username with the same password the login
// answers 409 {needSeller: true} and the customer repeats it with the seller's username.
class PortalController
{
public:
    explicit PortalController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    void Login(const std::shared_ptr<ApiCall> &call);
    void FinishLogin(const std::shared_ptr<ApiCall> &call, const User &user, const std::string &key);
    void StartSession(const std::shared_ptr<ApiCall> &call, const User &user, const std::string &key);
    void Me(const std::shared_ptr<ApiCall> &call);
    void ChangePassword(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_PORTALCONTROLLER_H
