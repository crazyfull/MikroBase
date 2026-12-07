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
    // a CDN or proxy keeps its connections to us open and reuses them: closing idle ones after 20 s (the default) races with its next request
    settings.keepAliveSeconds = 75;
    settings.maxRequestsPerSecondPerIp = 0;
    settings.contentSecurityPolicy = "default-src 'self'; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-eval'; img-src 'self' data:; font-src 'self' data:; frame-ancestors 'none'";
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

void WebApp::ServeFile(const UiFolder &folder, const std::string &path, const rizweb::HTTPRequest &req, rizweb::HTTPResponse &res)
{
    UiFolder::File file;
    if (!folder.Read(path, file)) {
        res.notFound();
        return;
    }
    // the files are edited on disk: always ask again, but "unchanged" is a short answer (the ETag) and not the whole file
    res.setHeaderField("Cache-Control", "no-cache");
    res.setHeaderField("ETag", file.etag);
    const std::string *known = req.headerField("If-None-Match");
    if (known && *known == file.etag) {
        res.flush(304);
        return;
    }
    if (path == "/" || path == "/index.html") {
        // the browser fetches all scripts in parallel: a slow or busy link (a CDN in front) is then not a chain of round trips
        const size_t marker = file.content.find("<!-- preload -->");
        if (marker != std::string::npos)
            file.content.replace(marker, 16, folder.ModulePreloads());
    }
    res.setContentType(file.mimeType);
    if (!res.isHeadRequest())
        res.write(file.content.data(), file.content.size());
    res.flush(200);
}

void WebApp::Handle(rizweb::HTTPClient &client, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res)
{
    const std::string &urlPath = req.urlPath();
    // the plain port only sends people to HTTPS (the HTTPS port is told by the local port of the connection)
    if (m_options.forceHttps && m_options.httpsPort != 0 && client.getLocalPort() != m_options.httpsPort) {
        const std::string *hostHeader = req.headerField("Host");
        std::string host = HostName(hostHeader);
        if (host.find(':') != std::string::npos)
            host = "[" + host + "]";
        if (host.empty())
            host = "localhost";
        res.redirect("https://" + host + (m_options.httpsPort == 443 ? std::string() : ":" + std::to_string(m_options.httpsPort)) + urlPath + (req.queryString().empty() ? std::string() : "?" + req.queryString()), 308);
        return;
    }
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
    ServeFile(portal ? m_portalFolder : m_panelFolder, rest, req, res);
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
