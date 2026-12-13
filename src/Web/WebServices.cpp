#include "WebServices.h"

namespace mikrobase {

WebServices::WebServices(WebContext &context, const WebApp::Options &options)
    : m_app(options, context.sites, context.ownerTokens, context.userTokens),
      m_ownerAuth(context),
      m_owners(context),
      m_routers(context),
      m_profiles(context),
      m_users(context),
      m_sessions(context),
      m_stats(context),
      m_settings(context),
      m_system(context),
      m_cloud(context),
      m_portalController(context)
{
    if (context.system) {
        m_app.PanelRouter().SetMaintenanceFlag(&context.system->maintenance);
        m_app.PortalRouter().SetMaintenanceFlag(&context.system->maintenance);
    }
    ApiRouter &panel = m_app.PanelRouter();
    m_ownerAuth.Register(panel);
    m_owners.Register(panel);
    m_routers.Register(panel);
    m_profiles.Register(panel);
    m_users.Register(panel);
    m_sessions.Register(panel);
    m_stats.Register(panel);
    m_settings.Register(panel);
    m_system.Register(panel);
    m_cloud.Register(panel);
    m_portalController.Register(m_app.PortalRouter());
    if (context.vpn) {
        m_vpn = std::make_unique<VpnController>(context, *context.vpn);
        m_vpn->Register(panel);
        m_vpnClient = std::make_unique<VpnClientController>(context, *context.vpn);
        m_vpnClient->Register(panel);
        m_vpnClient->Register(m_app.PortalRouter());
    }
}

} // namespace mikrobase
