#include "WebApp.h"

namespace mikrobase {

WebApp::WebApp(const Options &options, TokenStore &tokens)
    : m_options(options), m_web(4096, 0), m_router(m_web, tokens, options.cookieName, options.httpsPort != 0 && options.httpPort == 0)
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
}

void WebApp::ServeAssets(const AssetBundle &bundle)
{
    const AssetBundle *assets = &bundle;
    auto serve = [assets](rizweb::HTTPClient &, rizweb::HTTPRequest &req, rizweb::HTTPResponse &res) {
        std::string path = req.urlPath();
        if (path == "/")
            path = "/index.html";
        const AssetBundle::Asset *asset = assets->Find(path);
        if (!asset) {
            res.notFound();
            return;
        }
        res.setContentType(asset->mimeType);
        res.setHeaderField("Cache-Control", path == "/index.html" ? "no-cache" : "public, max-age=300");
        if (!res.isHeadRequest())
            res.write(reinterpret_cast<const char *>(asset->data), asset->size);
        res.flush(200);
    };
    m_web.get("/", serve);
    m_web.get("/*", serve);
}

bool WebApp::Start(std::string &error)
{
    if (!m_web.start()) {
        error = "cannot start the web server '" + m_options.title + "' (port " + std::to_string(m_options.httpPort) +
                " / " + std::to_string(m_options.httpsPort) + " in use?)";
        return false;
    }
    return true;
}

void WebApp::Stop()
{
    m_web.stop();
}

} // namespace mikrobase
