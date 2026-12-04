#ifndef MIKROBASE_WEBAPP_H
#define MIKROBASE_WEBAPP_H

#include <cstdint>
#include <string>

#include "ApiRouter.h"
#include "AssetBundle.h"
#include "SiteTable.h"
#include "TokenStore.h"
#include "clsWEBMaster.h"

namespace mikrobase {

// The web server of MikroBase: ONE listener (one port) for the owner panels and the user portals of all owners.
// The SiteTable decides from the Host header and the URL path which panel (and which owner) a request is for;
// the API of that panel is dispatched by its ApiRouter and every other GET is a file of its page, served from
// the AssetBundle compiled into the executable. The pages use relative URLs, so they work under any path.
class WebApp
{
public:
    struct Options
    {
        std::string listenIp = "0.0.0.0";
        uint16_t httpPort = 8080;        // 0 = no plain HTTP
        uint16_t httpsPort = 0;          // 0 = no HTTPS
        std::string certPath;            // empty with httpsPort set: a self-signed certificate is made
        std::string keyPath;
    };

    WebApp(const Options &options, const SiteTable &sites, TokenStore &ownerTokens, TokenStore &userTokens);
    ~WebApp() { Stop(); }
    WebApp(const WebApp &) = delete;
    WebApp &operator=(const WebApp &) = delete;

    ApiRouter &PanelRouter() { return m_panelRouter; }
    ApiRouter &PortalRouter() { return m_portalRouter; }
    // The bundles are optional (without them only the API answers) and must outlive the app.
    void ServePanelAssets(const AssetBundle &bundle) { m_panelAssets = &bundle; }
    void ServePortalAssets(const AssetBundle &bundle) { m_portalAssets = &bundle; }

    bool Start(std::string &error);
    void Stop();
    bool IsRunning() const { return m_web.isRunning(); }

private:
    void Handle(rizweb::HTTPClient &client, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res);
    static void ServeAsset(const AssetBundle *assets, const std::string &path, rizweb::HTTPResponse &res);

    Options m_options;
    const SiteTable &m_sites;
    rizweb::WEBMaster m_web;
    ApiRouter m_panelRouter;
    ApiRouter m_portalRouter;
    const AssetBundle *m_panelAssets = nullptr;
    const AssetBundle *m_portalAssets = nullptr;
};

} // namespace mikrobase

#endif // MIKROBASE_WEBAPP_H
