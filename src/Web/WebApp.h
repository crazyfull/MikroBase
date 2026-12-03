#ifndef MIKROBASE_WEBAPP_H
#define MIKROBASE_WEBAPP_H

#include <cstdint>
#include <memory>
#include <string>

#include "ApiRouter.h"
#include "AssetBundle.h"
#include "TokenStore.h"
#include "clsWEBMaster.h"

namespace mikrobase {

// One web server of MikroBase (the owner panel or the end user portal): its own RizWEB listener, its API routes
// and the files of its page, served from the AssetBundle compiled into the executable.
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
        std::string cookieName = "mb_session";
        std::string title = "MikroBase"; // only for logs
    };

    WebApp(const Options &options, TokenStore &tokens);
    ~WebApp() { Stop(); }
    WebApp(const WebApp &) = delete;
    WebApp &operator=(const WebApp &) = delete;

    ApiRouter &Router() { return m_router; }
    // Serves "/" (index.html) and the other files of the bundle; the bundle must outlive the app.
    void ServeAssets(const AssetBundle &bundle);

    bool Start(std::string &error);
    void Stop();
    bool IsRunning() const { return m_web.isRunning(); }

private:
    Options m_options;
    rizweb::WEBMaster m_web;
    ApiRouter m_router;
};

} // namespace mikrobase

#endif // MIKROBASE_WEBAPP_H
