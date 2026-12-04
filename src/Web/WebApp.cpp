#include "WebApp.h"

#include <cctype>

namespace mikrobase {

namespace {

// "Host: Panel.Example.com:8080" -> "panel.example.com"
std::string HostName(const std::string *header)
{
    if (!header)
        return std::string();
    std::string host = *header;
    if (!host.empty() && host[0] == '[') {                      // [::1]:8080
        size_t close = host.find(']');
        return close == std::string::npos ? host : host.substr(1, close - 1);
    }
    size_t colon = host.find(':');
    if (colon != std::string::npos)
        host.resize(colon);
    for (char &c : host)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    while (!host.empty() && host.back() == '.')
        host.pop_back();
    return host;
}

} // namespace

WebApp::WebApp(const Options &options, const SiteTable &sites, TokenStore &ownerTokens, TokenStore &userTokens)
    : m_options(options), m_sites(sites), m_web(4096, 0),
      m_panelRouter(ownerTokens, "mb_owner", options.httpsPort != 0 && options.httpPort == 0),
      m_portalRouter(userTokens, "mb_user", options.httpsPort != 0 && options.httpPort == 0)
{
    rizweb::HTTPSettings &settings = m_web.settings();
    settings.listenIp = options.listenIp;
    settings.httpPort = options.httpPort;
    settings.sslPort = options.httpsPort;
    settings.sslCertPath = options.certPath;
    settings.sslKeyPath = options.keyPath;
    settings.selfSignedTls = options.httpsPort != 0 && options.certPath.empty();
    settings.directoryBrowsing = false;
    settings.maxBodyBytes = 64 * 1024;      // API bodies are small
    settings.workerThreads = 1;
    settings.maxRequestsPerSecondPerIp = 0;
    settings.contentSecurityPolicy = "default-src 'self'; style-src 'self'; script-src 'self'; img-src 'self' data:; frame-ancestors 'none'";
    settings.hstsSeconds = options.httpsPort != 0 ? 15552000 : 0;

    rizweb::RouteHandler handler = [this](rizweb::HTTPClient &client, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res) {
        Handle(client, req, res);
    };
    m_web.get("/", handler);
    m_web.get("/*", handler);
    m_web.post("/*", handler);
    m_web.put("/*", handler);
    m_web.del("/*", handler);
}

void WebApp::ServeAsset(const AssetBundle *assets, const std::string &path, rizweb::HTTPResponse &res)
{
    const AssetBundle::Asset *asset = assets ? assets->Find(path == "/" ? "/index.html" : path) : nullptr;
    if (!asset) {
        res.notFound();
        return;
    }
    res.setContentType(asset->mimeType);
    res.setHeaderField("Cache-Control", (path == "/" || path == "/index.html") ? "no-cache" : "public, max-age=300");
    if (!res.isHeadRequest())
        res.write(reinterpret_cast<const char *>(asset->data), asset->size);
    res.flush(200);
}

void WebApp::Handle(rizweb::HTTPClient &client, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res)
{
    const std::string &urlPath = req.urlPath();
    const SiteTable::Match site = m_sites.Resolve(HostName(req.headerField("Host")), urlPath);
    const bool portal = site.kind == SiteTable::Kind::Portal;

    // "/shop" -> "/shop/": the pages use relative URLs
    if (!site.prefix.empty() && urlPath == site.prefix) {
        res.redirect(urlPath + "/", 301);
        return;
    }
    std::string rest = urlPath.substr(site.prefix.size());
    if (rest.empty())
        rest = "/";

    if (rest.compare(0, 5, "/api/") == 0) {
        ApiRouter::Site where;
        where.ownerId = site.ownerId;
        where.prefix = site.prefix;
        if (!(portal ? m_portalRouter : m_panelRouter).Dispatch(where, rest, client, req, res))
            res.notFound();
        return;
    }
    if (req.method() != rizweb::HTTPMethod::Get && req.method() != rizweb::HTTPMethod::Head) {
        res.notFound();
        return;
    }
    ServeAsset(portal ? m_portalAssets : m_panelAssets, rest, res);
}

bool WebApp::Start(std::string &error)
{
    if (!m_web.start()) {
        error = "cannot start the web server (port " + std::to_string(m_options.httpPort) + " / " +
                std::to_string(m_options.httpsPort) + " in use?)";
        return false;
    }
    return true;
}

void WebApp::Stop()
{
    m_web.stop();
}

} // namespace mikrobase
