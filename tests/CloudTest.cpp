// Tests of the cloud backups: the archive file, the queue, the ring, the restore rules. A folder on disk plays Google Drive.
//   SQLite: always. PostgreSQL: when MIKROBASE_TEST_PG is set (the live database; the archives are SQLite anyway).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unistd.h>

#include "Cloud/CloudService.h"
#include "Schema/DatabaseSeeder.h"
#include "Schema/SchemaMigrator.h"

using namespace mikrobase;
namespace fs = std::filesystem;

static int g_failures = 0;
static std::string g_label;

static void Check(bool condition, const std::string &what)
{
    std::printf("[%s] %s: %s\n", condition ? " ok " : "FAIL", g_label.c_str(), what.c_str());
    if (!condition)
        ++g_failures;
}

// "Google Drive" in a folder
class FakeStorage : public CloudStorage
{
public:
    explicit FakeStorage(std::string root) : m_root(std::move(root)) { fs::create_directories(m_root); }
    bool Quota(CloudQuota &quota, std::string &) override { quota.used = 10; quota.limit = 100; return true; }
    bool List(const std::string &, std::vector<CloudFile> &files, std::string &) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        files.clear();
        for (auto it = m_files.rbegin(); it != m_files.rend(); ++it)
            files.push_back(it->second);
        return true;
    }
    bool Upload(const std::string &, const std::string &localPath, const std::string &remoteName,
                const std::map<std::string, std::string> &properties, CloudFile &uploaded, std::string &error) override
    {
        if (m_failUploads) {
            error = "no network";
            return false;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        const std::string id = "f" + std::to_string(++m_seq);
        fs::copy_file(localPath, m_root + "/" + id, fs::copy_options::overwrite_existing);
        CloudFile file;
        file.id = id;
        file.name = remoteName;
        file.size = static_cast<int64_t>(fs::file_size(localPath));
        file.createdAt = 1000000 + m_seq;
        auto get = [&](const char *key) { auto it = properties.find(key); return it == properties.end() ? std::string() : it->second; };
        file.scope = get("scope");
        file.ownerId = std::atoll(get("ownerId").c_str());
        file.ownerName = get("ownerName");
        file.createdBy = get("createdBy");
        m_files[m_seq] = file;
        uploaded = file;
        return true;
    }
    bool Download(const std::string &fileId, const std::string &localPath, std::string &error) override
    {
        if (!fs::exists(m_root + "/" + fileId)) {
            error = "no such file";
            return false;
        }
        fs::copy_file(m_root + "/" + fileId, localPath, fs::copy_options::overwrite_existing);
        return true;
    }
    bool Delete(const std::string &fileId, std::string &) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto it = m_files.begin(); it != m_files.end(); ++it)
            if (it->second.id == fileId) {
                m_files.erase(it);
                break;
            }
        fs::remove(m_root + "/" + fileId);
        return true;
    }
    size_t Count(const std::string &scope, int64_t ownerId = -1)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        size_t n = 0;
        for (auto &e : m_files)
            if (e.second.scope == scope && (ownerId < 0 || e.second.ownerId == ownerId))
                ++n;
        return n;
    }
    std::atomic<bool> m_failUploads{false};

private:
    std::string m_root;
    std::mutex m_mutex;
    std::map<int, CloudFile> m_files;
    int m_seq = 0;
};

// hands the service a storage that the test also keeps
class StorageProxy : public CloudStorage
{
public:
    explicit StorageProxy(FakeStorage *real) : m_real(real) {}
    bool Quota(CloudQuota &q, std::string &e) override { return m_real->Quota(q, e); }
    bool List(const std::string &f, std::vector<CloudFile> &v, std::string &e) override { return m_real->List(f, v, e); }
    bool Upload(const std::string &f, const std::string &p, const std::string &n, const std::map<std::string, std::string> &props, CloudFile &u, std::string &e) override
    {
        return m_real->Upload(f, p, n, props, u, e);
    }
    bool Download(const std::string &i, const std::string &p, std::string &e) override { return m_real->Download(i, p, e); }
    bool Delete(const std::string &i, std::string &e) override { return m_real->Delete(i, e); }

private:
    FakeStorage *m_real;
};

static int64_t Scalar(Database &db, const std::string &sql, std::vector<DatabaseValue> params = {})
{
    DatabaseResult r = db.Execute(DatabaseStatement(sql, std::move(params)));
    return r.Ok() && r.RowCount() == 1 ? r.At(0, 0).AsInt64() : -1;
}

static void Exec(Database &db, const std::string &sql, std::vector<DatabaseValue> params = {})
{
    DatabaseResult r = db.Execute(DatabaseStatement(sql, std::move(params)));
    if (!r.Ok())
        std::printf("   sql failed: %s (%s)\n", sql.c_str(), r.Error().c_str());
}

static void Setting(Database &db, const std::string &name, const std::string &value)
{
    Exec(db, "DELETE FROM settings WHERE name = ?", {name});
    Exec(db, "INSERT INTO settings (name, value) VALUES (?, ?)", {name, value});
}

static void WaitIdle(CloudService &service)
{
    for (int i = 0; i < 600; ++i) {
        if (service.Queue().empty())
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    Check(false, "the queue did not finish");
}

static int64_t AddOwner(Database &db, const std::string &name)
{
    Exec(db, "INSERT INTO owners (username, password_hash, name, created_at) VALUES (?, 'x', ?, 1)", {name, name});
    return Scalar(db, "SELECT id FROM owners WHERE username = ?", {name});
}

static void AddUser(Database &db, int64_t owner, const std::string &name)
{
    Exec(db, "INSERT INTO users (owner_id, username, password, created_at) VALUES (?, ?, 'pw', 1)", {owner, name});
}

static void RunAll(Database &db, const std::string &work)
{
    std::string error;
    SchemaMigrator migrator(db);
    DatabaseSeeder seeder(db);
    Check(migrator.Migrate(error) && seeder.Seed(error), "setup: " + error);

    const int64_t admin = Scalar(db, "SELECT id FROM owners WHERE is_main = 1");
    const int64_t m1 = AddOwner(db, "member1");
    const int64_t m2 = AddOwner(db, "member2");
    AddUser(db, m1, "a1");
    AddUser(db, m1, "a2");
    AddUser(db, m2, "b1");
    AddUser(db, admin, "root1");

    Setting(db, "cloud.client_id", "id");
    Setting(db, "cloud.client_secret", "secret");
    Setting(db, "cloud.refresh_token", "token");
    Setting(db, "cloud.min_interval_minutes", "10");
    Setting(db, "cloud.keep_backups", "2");

    FakeStorage fake(work + "/drive");
    CloudService service(db, nullptr, work + "/work");
    service.SetStorageFactory([&](const CloudSettings &) { return std::make_unique<StorageProxy>(&fake); });
    int ownerHook = 0;
    service.SetOwnerRestoredHook([&](int64_t) { ++ownerHook; });
    service.SetTickMilliseconds(100000);
    service.Start();

    int64_t job = 0;
    int status = 0;

    // full backup (main owner only)
    Check(!service.EnqueueBackup("full", 0, m1, "member1", false, job, error, status) && status == 403, "a member cannot take a full backup");
    Check(service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status), "main owner queues a full backup: " + error);
    Check(!service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status) && (status == 409 || status == 429), "a second one is refused (queue or minimum gap)");
    WaitIdle(service);
    Check(fake.Count("full") == 1, "one full backup in the cloud");
    Check(!service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status) && status == 429, "minimum gap between two backups: " + error);

    // member backups of their own part
    Check(!service.EnqueueBackup("owner", m1, m2, "member2", false, job, error, status) && status == 403, "a member cannot back up another panel");
    Check(service.EnqueueBackup("owner", m1, m1, "member1", false, job, error, status), "member1 backs up its own part: " + error);
    WaitIdle(service);
    Check(fake.Count("owner", m1) == 1, "the member backup is in the cloud");

    std::vector<CloudFile> files;
    Check(service.List(files, error) && files.size() == 2, "listing shows both");
    CloudFile fullFile, ownerFile;
    for (const auto &f : files)
        (f.scope == "full" ? fullFile : ownerFile) = f;

    // change data after the backups
    Exec(db, "DELETE FROM users WHERE owner_id = ? AND username = 'a1'", {m1});
    AddUser(db, m1, "a3");
    AddUser(db, m2, "b2");
    Exec(db, "DELETE FROM users WHERE owner_id = ?", {admin});

    // restore rules
    Check(!service.EnqueueRestore(ownerFile, 0, m2, "member2", false, job, error, status) && status == 403, "member2 cannot restore the backup of member1");
    Check(!service.EnqueueRestore(fullFile, 0, m1, "member1", false, job, error, status) && status == 403, "a member cannot restore everything");

    // member1 restores its own part from its own backup
    Check(service.EnqueueRestore(ownerFile, m1, m1, "member1", false, job, error, status), "member1 restores its part: " + error);
    WaitIdle(service);
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {m1}) == 2 &&
              Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ? AND username = 'a1'", {m1}) == 1 &&
              Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ? AND username = 'a3'", {m1}) == 0,
          "member1 users are back as they were");
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {m2}) == 2, "member2 data was not touched");
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {admin}) == 0, "the main owner data was not touched either");
    Check(ownerHook == 1, "the restored hook ran");

    // member2 restores its part out of the full backup
    Check(service.EnqueueRestore(fullFile, m2, m2, "member2", false, job, error, status), "member2 restores its part from the full backup: " + error);
    WaitIdle(service);
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {m2}) == 1, "member2 has its old users again");
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {m1}) == 2, "member1 is untouched by that");

    // a member who is not inside the backup cannot restore from it (nothing is wiped)
    const int64_t late = AddOwner(db, "late");
    AddUser(db, late, "l1");
    Check(service.EnqueueRestore(fullFile, late, late, "late", false, job, error, status), "queued");
    WaitIdle(service);
    Check(Scalar(db, "SELECT COUNT(*) FROM users WHERE owner_id = ?", {late}) == 1, "a restore of a part that is not in the backup changes nothing");

    // history
    std::vector<CloudLogEntry> history;
    Check(service.History(0, 100, history, error), "history for the main owner");
    int failed = 0, restores = 0, backups = 0;
    for (const auto &h : history) {
        failed += h.success ? 0 : 1;
        restores += h.action == "restore";
        backups += h.action == "backup";
    }
    Check(backups == 2 && restores == 3 && failed == 1, "history counts: backups " + std::to_string(backups) + " restores " + std::to_string(restores) + " failed " + std::to_string(failed));
    Check(service.History(m2, 100, history, error) && history.size() == 1 && history[0].ownerName == "member2" && history[0].success, "a member sees only its own history");

    // ring: only the newest 2 full backups stay
    Setting(db, "cloud.min_interval_minutes", "0");
    for (int i = 0; i < 4; ++i) {
        service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status);
        WaitIdle(service);
    }
    Check(fake.Count("full") == 2, "ring keeps 2 full backups (" + std::to_string(fake.Count("full")) + ")");
    Check(fake.Count("owner", m1) == 1, "the ring of full backups does not touch the member backups");

    // a failing upload is reported and logged
    fake.m_failUploads = true;
    service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status);
    WaitIdle(service);
    fake.m_failUploads = false;
    service.History(0, 1, history, error);
    Check(!history.empty() && !history[0].success && history[0].message == "no network", "failed upload is logged with the reason");

    // the history is trimmed to the last N
    Setting(db, "cloud.history_keep", "10");
    for (int i = 0; i < 12; ++i) {
        fake.m_failUploads = true;
        service.EnqueueBackup("full", 0, admin, "admin", true, job, error, status);
        WaitIdle(service);
    }
    fake.m_failUploads = false;
    Check(Scalar(db, "SELECT COUNT(*) FROM cloud_log") == 10, "history keeps the last 10");

    // full restore (the live data of everybody goes back, cloud settings and history stay)
    service.History(0, 1, history, error);
    std::vector<CloudFile> now;
    service.List(now, error);
    CloudFile newestFull;
    for (const auto &f : now)
        if (f.scope == "full") {
            newestFull = f;
            break;
        }
    Exec(db, "DELETE FROM users");
    Check(service.EnqueueRestore(newestFull, 0, admin, "admin", true, job, error, status), "main owner restores everything: " + error);
    WaitIdle(service);
    Check(Scalar(db, "SELECT COUNT(*) FROM users") == 1 + 2 + 1 + 0, "all users are back");
    Check(Scalar(db, "SELECT COUNT(*) FROM settings WHERE name = 'cloud.client_id'") == 1, "cloud settings survive a full restore");
    Check(Scalar(db, "SELECT COUNT(*) FROM cloud_log") > 0, "history survives a full restore");

    service.Stop();
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    char dir[] = "/tmp/mikrobase-cloud-XXXXXX";
    if (!mkdtemp(dir))
        return 1;
    {
        g_label = "sqlite";
        DatabaseConfig config;
        config.sqlitePath = std::string(dir) + "/live.db";
        Database db;
        std::string error;
        const bool opened = db.Open(config, error);
        Check(opened, "open database: " + error);
        if (opened)
            RunAll(db, std::string(dir) + "/s");
        db.Close();
    }
    if (const char *connection = std::getenv("MIKROBASE_TEST_PG"); connection && *connection) {
        g_label = "postgres";
        DatabaseConfig config;
        config.type = DatabaseType::Postgres;
        config.postgresConnectionString = connection;
        Database db;
        std::string error;
        const bool opened = db.Open(config, error);
        Check(opened, "open database: " + error);
        if (opened) {
            const char *drop = "DROP TABLE IF EXISTS client_stats, vpn_notice_views, vpn_notices, vpn_configs, vpn_settings, owner_sites, server_stats, radius_stats, cloud_log, member_traffic, router_stats, sessions, user_profiles, profiles, routers, users, owners, settings, schema_migrations CASCADE";
            db.Execute(DatabaseStatement::Script(drop));
            RunAll(db, std::string(dir) + "/p");
            db.Execute(DatabaseStatement::Script(drop));
        }
        db.Close();
    } else {
        std::printf("[skip] postgres tests (set MIKROBASE_TEST_PG to a libpq connection string)\n");
    }
    if (!std::getenv("MB_KEEP"))
        fs::remove_all(dir);
    else
        std::printf("kept %s\n", dir);
    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
