#include "CloudService.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>

#include "BackupArchive.h"
#include "GoogleDriveStorage.h"
#include "Schema/SettingKeys.h"

namespace mikrobase {

namespace {

const size_t kMaxQueue = 20;
const int kPerOwnerQueue = 3;

int ToInt(const std::map<std::string, std::string> &values, const char *key, int fallback, int minimum, int maximum)
{
    auto it = values.find(key);
    if (it == values.end() || it->second.empty())
        return fallback;
    char *end = nullptr;
    long number = std::strtol(it->second.c_str(), &end, 10);
    if (*end != '\0')
        return fallback;
    return static_cast<int>(std::min<long>(std::max<long>(number, minimum), maximum));
}

std::string Stamp(int64_t unixTime)
{
    std::tm tm{};
    const std::time_t t = static_cast<std::time_t>(unixTime);
    gmtime_r(&t, &tm);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &tm);
    return buffer;
}

std::string SafeName(const std::string &text)
{
    std::string out;
    for (unsigned char c : text)
        if (std::isalnum(c) || c == '-' || c == '_')
            out += static_cast<char>(c);
    return out.empty() ? "owner" : out;
}

int64_t FileSize(const std::string &path)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    return ec ? 0 : static_cast<int64_t>(size);
}

} // namespace

CloudService::CloudService(Database &database, SystemControl *system, std::string workFolder)
    : m_database(database), m_system(system), m_workFolder(std::move(workFolder))
{
}

CloudService::~CloudService() { Stop(); }

void CloudService::Start()
{
    if (m_started.exchange(true))
        return;
    m_stop = false;
    std::error_code ec;
    std::filesystem::create_directories(m_workFolder, ec);
    m_thread = std::thread([this] { Run(); });
}

void CloudService::Stop()
{
    if (!m_started.exchange(false))
        return;
    m_stop = true;
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

bool CloudService::LoadSettings(CloudSettings &settings, std::string &error)
{
    DatabaseResult result = m_database.Execute(DatabaseStatement("SELECT name, value FROM settings WHERE name LIKE 'cloud.%'"));
    if (!result.Ok()) {
        error = result.Error();
        return false;
    }
    std::map<std::string, std::string> values;
    for (size_t i = 0; i < result.RowCount(); ++i)
        values[result.At(i, "name").AsString()] = result.At(i, "value").AsString();
    auto text = [&](const char *key, const std::string &fallback) {
        auto it = values.find(key);
        return it == values.end() || it->second.empty() ? fallback : it->second;
    };
    CloudSettings loaded;
    loaded.clientId = text(SettingKeys::CloudClientId, "");
    loaded.clientSecret = text(SettingKeys::CloudClientSecret, "");
    loaded.refreshToken = text(SettingKeys::CloudRefreshToken, "");
    loaded.folder = text(SettingKeys::CloudFolder, "default");
    loaded.autoEnabled = ToInt(values, SettingKeys::CloudAutoEnabled, 0, 0, 1) == 1;
    loaded.autoHours = ToInt(values, SettingKeys::CloudAutoHours, 24, 1, 8760);
    loaded.keepBackups = ToInt(values, SettingKeys::CloudKeepBackups, 7, 1, 1000);
    loaded.minIntervalMinutes = ToInt(values, SettingKeys::CloudMinIntervalMinutes, 10, 0, 100000);
    loaded.historyKeep = ToInt(values, SettingKeys::CloudHistoryKeep, 100, 10, 100000);
    settings = loaded;
    return true;
}

std::string CloudService::OwnerName(int64_t ownerId)
{
    DatabaseResult result = m_database.Execute(DatabaseStatement("SELECT username FROM owners WHERE id = ?", {ownerId}));
    return result.Ok() && result.RowCount() == 1 ? result.At(0, "username").AsString() : std::string();
}

int64_t CloudService::LastBackupAt(const std::string &scope, int64_t actorId)
{
    DatabaseResult result = scope == "full"
        ? m_database.Execute(DatabaseStatement("SELECT MAX(at) AS t FROM cloud_log WHERE action = 'backup' AND success = 1 AND scope = 'full'"))
        : m_database.Execute(DatabaseStatement("SELECT MAX(at) AS t FROM cloud_log WHERE action = 'backup' AND success = 1 AND scope = 'owner' AND owner_id = ?", {actorId}));
    return result.Ok() && result.RowCount() == 1 ? result.At(0, "t").AsInt64() : 0;
}

bool CloudService::Push(CloudJob job, int64_t &jobId, std::string &error, int &status)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_queue.size() >= kMaxQueue) {
        error = "The queue is full, try again later";
        status = 429;
        return false;
    }
    int own = 0;
    for (const CloudJob &queued : m_queue) {
        if (queued.actorId == job.actorId && ++own >= kPerOwnerQueue && job.actorId != 0) {
            error = "You already have " + std::to_string(kPerOwnerQueue) + " requests in the queue";
            status = 429;
            return false;
        }
        if (job.action == "backup" && queued.action == "backup" && queued.scope == job.scope &&
            (job.scope == "full" || queued.targetOwnerId == job.targetOwnerId)) {
            error = "A backup of the same data is already waiting in the queue";
            status = 409;
            return false;
        }
    }
    job.id = m_nextId++;
    job.queuedAt = std::time(nullptr);
    jobId = job.id;
    m_queue.push_back(std::move(job));
    m_wake.notify_all();
    return true;
}

bool CloudService::EnqueueBackup(const std::string &scope, int64_t targetOwnerId, int64_t actorId, const std::string &actorName, bool actorIsMain,
                                 int64_t &jobId, std::string &error, int &status)
{
    CloudSettings settings;
    if (!LoadSettings(settings, error)) {
        status = 500;
        return false;
    }
    if (!settings.Configured()) {
        error = "Google Drive is not set up yet";
        status = 409;
        return false;
    }
    if (scope != "full" && scope != "owner") {
        error = "scope must be full or owner";
        status = 400;
        return false;
    }
    if (scope == "full" && !actorIsMain) {
        error = "Only the main owner can back up everything";
        status = 403;
        return false;
    }
    if (scope == "owner" && !actorIsMain && targetOwnerId != actorId) {
        error = "You can back up your own data only";
        status = 403;
        return false;
    }
    // the least gap between two backups of the same data
    const int64_t last = LastBackupAt(scope, scope == "owner" ? targetOwnerId : actorId);
    const int64_t wait = last + static_cast<int64_t>(settings.minIntervalMinutes) * 60 - std::time(nullptr);
    if (actorId != 0 && last > 0 && wait > 0) {
        error = "The last backup was made a moment ago; wait " + std::to_string((wait + 59) / 60) + " more minute(s)";
        status = 429;
        return false;
    }
    CloudJob job;
    job.action = "backup";
    job.scope = scope;
    job.targetOwnerId = scope == "owner" ? targetOwnerId : 0;
    job.actorId = actorId;
    job.actorName = actorName;
    job.actorIsMain = actorIsMain;
    return Push(std::move(job), jobId, error, status);
}

bool CloudService::EnqueueRestore(const CloudFile &file, int64_t targetOwnerId, int64_t actorId, const std::string &actorName, bool actorIsMain,
                                  int64_t &jobId, std::string &error, int &status)
{
    CloudJob job;
    job.action = "restore";
    job.fileId = file.id;
    job.fileName = file.name;
    job.actorId = actorId;
    job.actorName = actorName;
    job.actorIsMain = actorIsMain;
    if (file.scope == "full" && targetOwnerId == 0) {
        if (!actorIsMain) {
            error = "Only the main owner can restore everything";
            status = 403;
            return false;
        }
        job.scope = "full";
    } else {
        // data of one owner: a member only its own
        const int64_t target = targetOwnerId != 0 ? targetOwnerId : file.ownerId;
        if (file.scope == "owner" && target != file.ownerId) {
            error = "This backup holds the data of another panel";
            status = 403;
            return false;
        }
        if (!actorIsMain && target != actorId) {
            error = "You can restore your own data only";
            status = 403;
            return false;
        }
        job.scope = "owner";
        job.targetOwnerId = target;
    }
    return Push(std::move(job), jobId, error, status);
}

std::vector<CloudJob> CloudService::Queue()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return std::vector<CloudJob>(m_queue.begin(), m_queue.end());
}

GoogleDriveSettings CloudService::DriveSettings(const CloudSettings &settings)
{
    GoogleDriveSettings drive;
    drive.clientId = settings.clientId;
    drive.clientSecret = settings.clientSecret;
    drive.refreshToken = settings.refreshToken;
    // for tests and for networks that reach Google through a gateway
    if (const char *api = std::getenv("MIKROBASE_GOOGLE_API"); api && *api)
        drive.apiBase = api;
    if (const char *token = std::getenv("MIKROBASE_GOOGLE_TOKEN_URL"); token && *token)
        drive.tokenUrl = token;
    if (const char *device = std::getenv("MIKROBASE_GOOGLE_DEVICE_URL"); device && *device)
        drive.deviceUrl = device;
    return drive;
}

bool CloudService::AuthStart(GoogleDeviceAuth &auth, std::string &error)
{
    CloudSettings settings;
    if (!LoadSettings(settings, error))
        return false;
    return GoogleAuth::Start(DriveSettings(settings), auth, error);
}

GoogleDevicePoll CloudService::AuthPoll(const std::string &deviceCode)
{
    CloudSettings settings;
    GoogleDevicePoll poll;
    if (!LoadSettings(settings, poll.error)) {
        poll.status = GoogleDevicePoll::Failed;
        return poll;
    }
    poll = GoogleAuth::Poll(DriveSettings(settings), deviceCode);
    if (poll.status == GoogleDevicePoll::Done) {
        DatabaseResult saved = m_database.ExecuteTransaction({
            DatabaseStatement("DELETE FROM settings WHERE name = ?", {std::string(SettingKeys::CloudRefreshToken)}),
            DatabaseStatement("INSERT INTO settings (name, value) VALUES (?, ?)", {std::string(SettingKeys::CloudRefreshToken), poll.refreshToken})});
        if (!saved.Ok()) {
            poll.status = GoogleDevicePoll::Failed;
            poll.error = "cannot save the refresh token: " + saved.Error();
        }
        poll.refreshToken.clear();      // it never goes to the browser
        m_storageStale = true;
    }
    return poll;
}

CloudStorage *CloudService::Storage(const CloudSettings &settings, std::string &error)
{
    if (!settings.Configured()) {
        error = "Google Drive is not set up yet";
        return nullptr;
    }
    if (m_storageStale.exchange(false) || !m_storage) {
        if (m_factory) {
            m_storage = m_factory(settings);
        } else {
            m_storage = std::make_unique<GoogleDriveStorage>(DriveSettings(settings));
        }
    }
    return m_storage.get();
}

bool CloudService::Quota(CloudQuota &quota, std::string &error)
{
    CloudSettings settings;
    if (!LoadSettings(settings, error))
        return false;
    std::lock_guard<std::mutex> lock(m_driveMutex);
    CloudStorage *storage = Storage(settings, error);
    return storage && storage->Quota(quota, error);
}

bool CloudService::List(std::vector<CloudFile> &files, std::string &error)
{
    CloudSettings settings;
    if (!LoadSettings(settings, error))
        return false;
    std::lock_guard<std::mutex> lock(m_driveMutex);
    CloudStorage *storage = Storage(settings, error);
    if (!storage || !storage->List(settings.folder, files, error))
        return false;
    std::sort(files.begin(), files.end(), [](const CloudFile &a, const CloudFile &b) { return a.createdAt > b.createdAt; });
    return true;
}

bool CloudService::Delete(const std::string &fileId, std::string &error)
{
    CloudSettings settings;
    if (!LoadSettings(settings, error))
        return false;
    std::lock_guard<std::mutex> lock(m_driveMutex);
    CloudStorage *storage = Storage(settings, error);
    return storage && storage->Delete(fileId, error);
}

bool CloudService::History(int64_t ownerId, int limit, std::vector<CloudLogEntry> &rows, std::string &error)
{
    limit = std::min(std::max(limit, 1), 1000);
    const std::string select = "SELECT id, at, owner_id, owner_name, action, scope, file_name, success, message, seconds, size_bytes FROM cloud_log";
    DatabaseResult result = ownerId == 0
        ? m_database.Execute(DatabaseStatement(select + " ORDER BY id DESC LIMIT " + std::to_string(limit)))
        : m_database.Execute(DatabaseStatement(select + " WHERE owner_id = ? ORDER BY id DESC LIMIT " + std::to_string(limit), {ownerId}));
    if (!result.Ok()) {
        error = result.Error();
        return false;
    }
    rows.clear();
    for (size_t i = 0; i < result.RowCount(); ++i) {
        CloudLogEntry e;
        e.id = result.At(i, "id").AsInt64();
        e.at = result.At(i, "at").AsInt64();
        e.ownerId = result.At(i, "owner_id").AsInt64();
        e.ownerName = result.At(i, "owner_name").AsString();
        e.action = result.At(i, "action").AsString();
        e.scope = result.At(i, "scope").AsString();
        e.fileName = result.At(i, "file_name").AsString();
        e.success = result.At(i, "success").AsInt64() == 1;
        e.message = result.At(i, "message").AsString();
        e.seconds = result.At(i, "seconds").AsInt64();
        e.sizeBytes = result.At(i, "size_bytes").AsInt64();
        rows.push_back(std::move(e));
    }
    return true;
}

void CloudService::WriteLog(const CloudJob &job, bool success, const std::string &message, int64_t seconds, int64_t size)
{
    DatabaseResult result = m_database.Execute(DatabaseStatement(
        "INSERT INTO cloud_log (at, owner_id, owner_name, action, scope, file_name, success, message, seconds, size_bytes) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {static_cast<int64_t>(std::time(nullptr)), job.actorId, job.actorName, job.action, job.scope, job.fileName,
         static_cast<int64_t>(success ? 1 : 0), message, seconds, size}));
    if (!result.Ok()) {
        std::fprintf(stderr, "cloud: cannot write the history: %s\n", result.Error().c_str());
        return;
    }
    CloudSettings settings;
    std::string ignored;
    if (!LoadSettings(settings, ignored))
        return;
    m_database.Execute(DatabaseStatement(
        "DELETE FROM cloud_log WHERE id NOT IN (SELECT id FROM (SELECT id FROM cloud_log ORDER BY id DESC LIMIT " +
        std::to_string(settings.historyKeep) + ") AS newest)"));
}

void CloudService::Stage(CloudJob &job, const char *stage)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    job.stage = stage;
    if (!m_queue.empty() && m_queue.front().id == job.id)
        m_queue.front().stage = stage;
}

void CloudService::Run()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stop) {
        if (m_queue.empty()) {
            m_wake.wait_for(lock, std::chrono::milliseconds(m_tickMs));
            if (m_stop)
                break;
            if (m_queue.empty()) {
                lock.unlock();
                AutoCheck();
                lock.lock();
                continue;
            }
        }
        CloudJob job = m_queue.front();
        m_queue.front().running = true;
        job.running = true;
        lock.unlock();
        Execute(job);
        lock.lock();
        if (!m_queue.empty())
            m_queue.pop_front();
    }
}

void CloudService::AutoCheck()
{
    CloudSettings settings;
    std::string error;
    if (!LoadSettings(settings, error) || !settings.autoEnabled || !settings.Configured())
        return;
    DatabaseResult last = m_database.Execute(DatabaseStatement("SELECT at, success FROM cloud_log WHERE action = 'backup' AND owner_id = 0 ORDER BY id DESC LIMIT 1"));
    int64_t due = 0;
    if (last.Ok() && last.RowCount() == 1) {
        const int64_t gap = static_cast<int64_t>(settings.autoHours) * 3600;
        due = last.At(0, "at").AsInt64() + (last.At(0, "success").AsInt64() == 1 ? gap : std::min<int64_t>(gap, 1800));
    }
    if (std::time(nullptr) < due)
        return;
    int64_t id = 0;
    int status = 0;
    CloudJob job;
    job.action = "backup";
    job.scope = "full";
    job.actorId = 0;
    job.actorName = "auto";
    job.actorIsMain = true;
    Push(std::move(job), id, error, status);
}

void CloudService::Execute(CloudJob &job)
{
    const auto started = std::chrono::steady_clock::now();
    bool ok = false;
    bool restart = false;
    std::string error;
    std::string fileName = job.fileName;
    int64_t size = 0;
    CloudSettings settings;
    if (!LoadSettings(settings, error)) {
        ok = false;
    } else {
        std::lock_guard<std::mutex> lock(m_driveMutex);
        CloudStorage *storage = Storage(settings, error);
        if (storage) {
            if (job.action == "backup") {
                ok = DoBackup(job, settings, *storage, fileName, size, error);
            } else {
                ok = DoRestore(job, *storage, restart, error);
            }
        }
    }
    job.fileName = fileName;
    const int64_t seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count();
    WriteLog(job, ok, ok ? std::string() : error, seconds, size);
    if (!ok)
        std::fprintf(stderr, "cloud: %s failed: %s\n", job.action.c_str(), error.c_str());
    if (restart && m_system)
        m_system->Restart();
}

bool CloudService::DoBackup(CloudJob &job, const CloudSettings &settings, CloudStorage &storage, std::string &fileName, int64_t &size, std::string &error)
{
    const int64_t now = std::time(nullptr);
    std::string ownerName = job.scope == "owner" ? OwnerName(job.targetOwnerId) : std::string();
    if (job.scope == "owner" && ownerName.empty()) {
        error = "The owner does not exist";
        return false;
    }
    BackupMeta meta;
    meta.scope = job.scope;
    meta.ownerId = job.targetOwnerId;
    meta.ownerName = ownerName;
    meta.createdBy = job.actorName;
    meta.createdAt = now;
    fileName = job.scope == "full" ? "mikrobase-full-" + Stamp(now) + ".mbk"
                                   : "mikrobase-owner-" + SafeName(ownerName) + "-" + Stamp(now) + ".mbk";
    job.fileName = fileName;
    const std::string path = m_workFolder + "/" + fileName;

    Stage(job, "creating the backup file");
    if (!BackupArchive::Create(m_database, job.targetOwnerId, meta, path, error)) {
        std::remove(path.c_str());
        return false;
    }
    size = FileSize(path);
    Stage(job, "uploading");
    CloudFile uploaded;
    const bool sent = storage.Upload(settings.folder, path, fileName,
                                     {{"scope", job.scope}, {"ownerId", std::to_string(job.targetOwnerId)}, {"ownerName", ownerName}, {"createdBy", job.actorName}},
                                     uploaded, error);
    std::remove(path.c_str());
    if (!sent)
        return false;
    Stage(job, "removing old backups");
    ApplyRing(settings, storage, job.scope, job.targetOwnerId);
    return true;
}

// Only the newest N backups of one kind stay (the full ones; the ones of each owner).
void CloudService::ApplyRing(const CloudSettings &settings, CloudStorage &storage, const std::string &scope, int64_t ownerId)
{
    std::vector<CloudFile> files;
    std::string error;
    if (!storage.List(settings.folder, files, error))
        return;
    std::sort(files.begin(), files.end(), [](const CloudFile &a, const CloudFile &b) { return a.createdAt > b.createdAt; });
    int kept = 0;
    for (const CloudFile &file : files) {
        if (file.scope != scope || (scope == "owner" && file.ownerId != ownerId))
            continue;
        if (++kept > settings.keepBackups)
            storage.Delete(file.id, error);
    }
}

bool CloudService::DoRestore(CloudJob &job, CloudStorage &storage, bool &restartNeeded, std::string &error)
{
    const std::string path = m_workFolder + "/restore-" + std::to_string(job.id) + ".mbk";
    Stage(job, "downloading");
    if (!storage.Download(job.fileId, path, error)) {
        std::remove(path.c_str());
        return false;
    }
    bool ok = false;
    {
        Database archive;
        BackupMeta meta;
        Stage(job, "checking the backup file");
        if (BackupArchive::Open(path, archive, meta, error)) {
            if (job.scope == "full" && meta.scope != "full") {
                error = "This backup does not hold the whole database";
            } else if (job.scope == "owner" && meta.scope == "owner" && meta.ownerId != job.targetOwnerId) {
                error = "This backup holds the data of another panel";
            } else if (job.scope == "owner" && !job.actorIsMain && job.targetOwnerId != job.actorId) {
                error = "You can restore your own data only";
            } else {
                DatabaseResult has = archive.Execute(DatabaseStatement("SELECT COUNT(*) AS c FROM owners WHERE id = ?", {job.targetOwnerId}));
                if (job.scope == "owner" && (!has.Ok() || has.At(0, "c").AsInt64() == 0)) {
                    error = "This backup has no data of this panel";
                } else {
                    Stage(job, "restoring");
                    if (m_system) {
                        m_system->maintenance = true;
                        m_system->Quiesce();
                    }
                    if (job.scope == "full") {
                        ok = BackupArchive::RestoreFull(m_database, archive, m_workFolder, error);
                        restartNeeded = ok;     // everything is read again after the restart
                    } else {
                        ok = BackupArchive::RestoreOwner(m_database, archive, job.targetOwnerId, m_workFolder, error);
                    }
                    if (m_system && !restartNeeded) {
                        m_system->Resume();
                        m_system->maintenance = false;
                    }
                    if (ok && job.scope == "owner" && m_ownerRestored)
                        m_ownerRestored(job.targetOwnerId);
                }
            }
        }
        archive.Close();
    }
    std::remove(path.c_str());
    return ok;
}

} // namespace mikrobase
