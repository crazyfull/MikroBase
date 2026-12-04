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
#include "SystemController.h"
#include "UserController.h"
#include "WebApp.h"
#include "WebContext.h"

namespace mikrobase {

// The web server of MikroBase with all its API routes:
//   owner panel (cookie mb_owner) - owners, routers, profiles, users, sessions, stats, settings
//   user portal (cookie mb_user)  - the customer's own page
// Both are served by one port; each owner can give them an own domain / path (SiteTable).
class WebServices
{
public:
    WebServices(WebContext &context, const WebApp::Options &options);

    // The bundles are optional (without them only the API answers). They must outlive the services.
    void ServePanelAssets(const AssetBundle &bundle) { m_app.ServePanelAssets(bundle); }
    void ServePortalAssets(const AssetBundle &bundle) { m_app.ServePortalAssets(bundle); }

    bool Start(std::string &error) { return m_app.Start(error); }
    void Stop() { m_app.Stop(); }

private:
    WebApp m_app;
    OwnerAuthController m_ownerAuth;
    OwnerController m_owners;
    RouterController m_routers;
    ProfileController m_profiles;
    UserController m_users;
    SessionController m_sessions;
    StatsController m_stats;
    SettingsController m_settings;
    SystemController m_system;
    PortalController m_portalController;
};

} // namespace mikrobase

#endif // MIKROBASE_WEBSERVICES_H
