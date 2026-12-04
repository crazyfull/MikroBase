#ifndef MIKROBASE_SYSTEMCONTROLLER_H
#define MIKROBASE_SYSTEMCONTROLLER_H

#include <atomic>

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// The database and the HTTPS setup of MikroBase (main owner only).
//   GET  /api/system/https               {enabled, port, forceHttps, mode: selfsigned|custom, certPath, keyPath}
//   PUT  /api/system/https               the same; a custom certificate is given as paths (certPath, keyPath) or pasted
//                                        (certPem, keyPem: stored below the configuration folder, key file mode 0600).
//                                        Answers {restartRequired: true}.
//   POST /api/system/restart             restarts MikroBase (HTTPS changes apply after it)
//   GET  /api/system/database            {type, sqlitePath, postgresHost}
//   POST /api/system/database            {type: "sqlite", sqlitePath} | {type: "postgres", connection: "host=... dbname=..."}
//        Opens the target (it must be empty), copies all data into it, writes the configuration file and restarts
//        MikroBase on the new database. The old database is not touched (it stays as a backup).
class SystemController
{
public:
    explicit SystemController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    void Switch(const std::shared_ptr<ApiCall> &call);
    void GetHttps(const std::shared_ptr<ApiCall> &call);
    void PutHttps(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
    std::atomic<bool> m_switching{false};
};

} // namespace mikrobase

#endif // MIKROBASE_SYSTEMCONTROLLER_H
