#ifndef MIKROBASE_WEBSERVICES_H
#define MIKROBASE_WEBSERVICES_H

#include <string>

#include "OwnerAuthController.h"
#include "OwnerController.h"
#include "PortalController.h"
#include "ProfileController.h"
#include "RouterController.h"
#include "SessionController.h"
#include "SettingsController.h"
#include "StatsController.h"
#include "UserController.h"
#include "WebApp.h"
#include "WebContext.h"

namespace mikrobase {

// Both web servers of MikroBase with all their API routes:
//   the owner panel   (cookie mb_owner) - owners, routers, profiles, users, sessions, stats, settings
//   the user portal   (cookie mb_user)  - the customer's own page
// They listen on different ports, so each has its own address.
class WebServices
{
public:
    WebServices(WebContext &context, const WebApp::Options &panel, const WebApp::Options &portal);

    // The bundles are optional (without them only the API answers). They must outlive the services.
    void ServePanelAssets(const AssetBundle &bundle) { m_panel.ServeAssets(bundle); }
    void ServePortalAssets(const AssetBundle &bundle) { m_portal.ServeAssets(bundle); }

    bool Start(std::string &error);
    void Stop();

private:
    WebApp m_panel;
    WebApp m_portal;
    OwnerAuthController m_ownerAuth;
    OwnerController m_owners;
    RouterController m_routers;
    ProfileController m_profiles;
    UserController m_users;
    SessionController m_sessions;
    StatsController m_stats;
    SettingsController m_settings;
    PortalController m_portalController;
};

} // namespace mikrobase

#endif // MIKROBASE_WEBSERVICES_H
