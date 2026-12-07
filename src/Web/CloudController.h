#ifndef MIKROBASE_CLOUDCONTROLLER_H
#define MIKROBASE_CLOUDCONTROLLER_H

#include <atomic>
#include <functional>

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// Backups to Google Drive. Every owner may take backups and restore its own part; the settings belong to the main owner.
//   GET    /api/cloud/status            {configured, isMain, minIntervalMinutes, queue: [...]}   (a member sees its own requests)
//   GET    /api/cloud/settings          main: {clientId, clientSecretSet, refreshTokenSet, folder, autoEnabled, autoHours,
//                                              keepBackups, minIntervalMinutes, historyKeep}
//   PUT    /api/cloud/settings          main: the same names (secrets only when sent and not empty)
//   GET    /api/cloud/quota             main: {used, limit}  (the Drive space)
//   GET    /api/cloud/backups           the backups of the folder (a member: its own and the full ones)
//   POST   /api/cloud/backups           {scope?: "full"|"owner", ownerId?}  queues a backup (a member: its own part)
//   POST   /api/cloud/backups/:id/restore  {ownerId?}  queues a restore (a member: only its own part)
//   DELETE /api/cloud/backups/:id       main
//   GET    /api/cloud/history           the last backups / restores (a member: its own)
class CloudController
{
public:
    explicit CloudController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    // Runs blocking work (Google Drive, database) off the web thread; at most a few at a time.
    void Background(const std::shared_ptr<ApiCall> &call, std::function<void()> work);

    WebContext &m_context;
    std::atomic<int> m_helpers{0};
};

} // namespace mikrobase

#endif // MIKROBASE_CLOUDCONTROLLER_H
