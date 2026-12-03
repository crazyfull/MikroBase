#include "WebServices.h"

namespace mikrobase {

static WebApp::Options WithCookie(WebApp::Options options, const char *cookie, const char *title)
{
    options.cookieName = cookie;
    options.title = title;
    return options;
}

WebServices::WebServices(WebContext &context, const WebApp::Options &panel, const WebApp::Options &portal)
    : m_panel(WithCookie(panel, "mb_owner", "owner panel"), context.ownerTokens),
      m_portal(WithCookie(portal, "mb_user", "user portal"), context.userTokens),
      m_ownerAuth(context),
      m_owners(context),
      m_routers(context),
      m_profiles(context),
      m_users(context),
      m_sessions(context),
      m_stats(context),
      m_settings(context),
      m_portalController(context)
{
    m_ownerAuth.Register(m_panel.Router());
    m_owners.Register(m_panel.Router());
    m_routers.Register(m_panel.Router());
    m_profiles.Register(m_panel.Router());
    m_users.Register(m_panel.Router());
    m_sessions.Register(m_panel.Router());
    m_stats.Register(m_panel.Router());
    m_settings.Register(m_panel.Router());
    m_portalController.Register(m_portal.Router());
}

bool WebServices::Start(std::string &error)
{
    if (!m_panel.Start(error))
        return false;
    if (!m_portal.Start(error)) {
        m_panel.Stop();
        return false;
    }
    return true;
}

void WebServices::Stop()
{
    m_panel.Stop();
    m_portal.Stop();
}

} // namespace mikrobase
