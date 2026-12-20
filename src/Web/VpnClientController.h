#ifndef MIKROBASE_VPNCLIENTCONTROLLER_H
#define MIKROBASE_VPNCLIENTCONTROLLER_H

#include "ApiRouter.h"
#include "Repositories/VpnRepository.h"
#include "UserAuthenticator.h"
#include "WebContext.h"

namespace mikrobase {

// The API of the VPN app (arspand). No session: every request carries the username and password of the end user, which
// are the same as for the user portal and the RADIUS login. Both addresses (the user portal and the panel) answer it.
//   POST /api/client/v1/sync          {username, password, seller?, etag?}   account + settings + configs + notices
//   POST /api/client/v1/notices/seen  {username, password, seller?, ids: []}  the user saw these notices once more
//   POST /api/client/v1/sessions      {username, password, seller?, limit?, before?}   the connections of the user, newest first
//   POST /api/client/v1/password      {username, password, newPassword, seller?}       a new password for the user
// The full description is in docs/VPN_APP_API.md.
class VpnClientController
{
public:
    VpnClientController(WebContext &context, VpnRepository &vpn) : m_context(context), m_vpn(vpn), m_authenticator(context) {}
    void Register(ApiRouter &router);

private:
    void Sync(const std::shared_ptr<ApiCall> &call);
    void Seen(const std::shared_ptr<ApiCall> &call);
    void Sessions(const std::shared_ptr<ApiCall> &call);
    void CountRequest(const std::shared_ptr<ApiCall> &call, const User &user);
    void ChangePassword(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
    VpnRepository &m_vpn;
    UserAuthenticator m_authenticator;
};

} // namespace mikrobase

#endif // MIKROBASE_VPNCLIENTCONTROLLER_H
