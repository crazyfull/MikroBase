#ifndef MIKROBASE_CLOUDSERVICE_H
#define MIKROBASE_CLOUDSERVICE_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "CloudStorage.h"
#include "GoogleDriveStorage.h"
#include "Database/Database.h"
#include "Web/SystemControl.h"

namespace mikrobase {

struct CloudSettings
{
    std::string clientId;
    std::string clientSecret;
    std::string refreshToken;
    std::string folder = "default";
    bool autoEnabled = false;
    int autoHours = 24;
    int keepBackups = 7;
    int minIntervalMinutes = 10;
    int historyKeep = 100;

    bool Configured() const { return !clientId.empty() && !clientSecret.empty() && !refreshToken.empty(); }
};

// One line of the history.
struct CloudLogEntry
{
    int64_t id = 0;
    int64_t at = 0;
    int64_t ownerId = 0;
    std::string ownerName;      // who asked ("auto" for the automatic backup)
    std::string action;         // "backup" | "restore"
    std::string scope;          // "full" | "owner"
    std::string fileName;
    bool success = false;
    std::string message;
    int64_t seconds = 0;
    int64_t sizeBytes = 0;
};

// One request in the queue.
struct CloudJob
{
    int64_t id = 0;
    std::string action;         // "backup" | "restore"
    std::string scope;          // "full" | "owner"
    int64_t targetOwnerId = 0;  // scope owner: whose data
    int64_t actorId = 0;        // who asked (0 = the automatic backup)
    std::string actorName;
    bool actorIsMain = false;
    std::string fileId;         // restore: the file in the cloud
    std::string fileName;
    std::string stage = "waiting";
    bool running = false;
    int64_t queuedAt = 0;
};

// Backups and restores. Every request goes into one queue and a single worker thread runs them one after another,
// so two of them never touch the database at the same time. The worker also starts the automatic backups.
// The queue lives in memory only (after a restart the waiting requests are gone; the history stays in the database).
class CloudService
{
public:
    typedef std::function<std::unique_ptr<CloudStorage>(const CloudSettings &)> StorageFactory;

    CloudService(Database &database, SystemControl *system, std::string workFolder);
    ~CloudService();

    void SetStorageFactory(StorageFactory factory) { m_factory = std::move(factory); }
    // Called on the worker thread after the data of one owner was replaced (refresh caches, drop its online users).
    void SetOwnerRestoredHook(std::function<void(int64_t)> hook) { m_ownerRestored = std::move(hook); }
    // How often the worker looks for an automatic backup (tests make it short).
    void SetTickMilliseconds(int ms) { m_tickMs = ms; }

    void Start();
    void Stop();

    // Blocking database read of the cloud settings (never from the reactor thread).
    bool LoadSettings(CloudSettings &settings, std::string &error);
    // The settings changed: connect again with the new ones.
    void SettingsChanged() { m_storageStale = true; }

    // ---- the queue. false + error (and `status` an HTTP like code) when the request is refused.
    bool EnqueueBackup(const std::string &scope, int64_t targetOwnerId, int64_t actorId, const std::string &actorName, bool actorIsMain,
                       int64_t &jobId, std::string &error, int &status);
    bool EnqueueRestore(const CloudFile &file, int64_t targetOwnerId, int64_t actorId, const std::string &actorName, bool actorIsMain,
                        int64_t &jobId, std::string &error, int &status);
    std::vector<CloudJob> Queue();

    // ---- the cloud itself (blocking; use a helper thread from the web API). They wait for a running job.
    bool Quota(CloudQuota &quota, std::string &error);
    bool List(std::vector<CloudFile> &files, std::string &error);
    bool Delete(const std::string &fileId, std::string &error);

    // ---- "Connect to Google": the device flow; on success the refresh token is saved in the settings.
    bool AuthStart(GoogleDeviceAuth &auth, std::string &error);
    GoogleDevicePoll AuthPoll(const std::string &deviceCode);

    // Newest first. ownerId 0 = everybody (main owner), otherwise only the entries of that owner.
    bool History(int64_t ownerId, int limit, std::vector<CloudLogEntry> &rows, std::string &error);

private:
    void Run();
    void AutoCheck();
    void Execute(CloudJob &job);
    bool DoBackup(CloudJob &job, const CloudSettings &settings, CloudStorage &storage, std::string &fileName, int64_t &size, std::string &error);
    bool DoRestore(CloudJob &job, CloudStorage &storage, bool &restartNeeded, std::string &error);
    void ApplyRing(const CloudSettings &settings, CloudStorage &storage, const std::string &scope, int64_t ownerId);
    void WriteLog(const CloudJob &job, bool success, const std::string &message, int64_t seconds, int64_t size);
    void Stage(CloudJob &job, const char *stage);
    bool Push(CloudJob job, int64_t &jobId, std::string &error, int &status);
    static GoogleDriveSettings DriveSettings(const CloudSettings &settings);
    CloudStorage *Storage(const CloudSettings &settings, std::string &error);   // m_driveMutex must be held
    std::string OwnerName(int64_t ownerId);
    int64_t LastBackupAt(const std::string &scope, int64_t actorId);

    Database &m_database;
    SystemControl *m_system;
    std::string m_workFolder;
    StorageFactory m_factory;
    std::function<void(int64_t)> m_ownerRestored;
    int m_tickMs = 20000;

    std::mutex m_mutex;                 // the queue
    std::condition_variable m_wake;
    std::deque<CloudJob> m_queue;       // the running job stays at the front
    int64_t m_nextId = 1;
    std::thread m_thread;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_started{false};

    std::mutex m_driveMutex;            // one use of the cloud at a time
    std::unique_ptr<CloudStorage> m_storage;
    std::atomic<bool> m_storageStale{true};
};

} // namespace mikrobase

#endif // MIKROBASE_CLOUDSERVICE_H
