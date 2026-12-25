#ifndef MIKROBASE_VPNCONTROLLER_H
#define MIKROBASE_VPNCONTROLLER_H

#include "ApiRouter.h"
#include "Models/Vpn.h"
#include "Repositories/VpnRepository.h"
#include "WebContext.h"

namespace mikrobase {

// The VPN page of the panel: every owner (the main owner and every member) edits its own data, which the VPN app receives.
//   GET    /api/vpn                    {settings, configs, notices}
//   PUT    /api/vpn/settings           {dns, refreshMinutes, reconnectDelaySeconds}
//   GET    /api/vpn/configs            POST /api/vpn/configs            GET|PUT|DELETE /api/vpn/configs/:id
//   PUT    /api/vpn/configs/order      {ids: [..]}   the order the app shows them in
//   GET    /api/vpn/notices            POST /api/vpn/notices            GET|PUT|DELETE /api/vpn/notices/:id
// The full description of the fields is in docs/VPN_APP_API.md.
class VpnController
{
public:
    VpnController(WebContext &context, VpnRepository &vpn) : m_context(context), m_vpn(vpn) {}
    void Register(ApiRouter &router);

    // Validation shared with the tests: false answers the call with 400.
    static bool ReadConfig(const std::shared_ptr<ApiCall> &call, VpnConfig &config, bool creating);
    static bool ReadNotice(const std::shared_ptr<ApiCall> &call, VpnNotice &notice, bool creating);
    static bool ReadSettings(const std::shared_ptr<ApiCall> &call, VpnSettings &settings);

private:
    void ListAll(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
    VpnRepository &m_vpn;
};

} // namespace mikrobase

#endif // MIKROBASE_VPNCONTROLLER_H
