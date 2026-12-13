#include "Application.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <thread>
#include <unistd.h>

#include "Cloud/CloudService.h"
#include "Core/BuildInfo.h"
#include "Core/StartupConfig.h"
#include "Database/Database.h"
#include "Radius/RadiusService.h"
#include "Repositories/MetricsRepository.h"
#include "Repositories/OwnerRepository.h"
#include "Repositories/ProfileRepository.h"
#include "Repositories/RouterRepository.h"
#include "Repositories/SessionRepository.h"
#include "Repositories/SettingsRepository.h"
#include "Repositories/UserProfileRepository.h"
#include "Repositories/VpnRepository.h"
#include "Repositories/UserRepository.h"
#include "Schema/DatabaseSeeder.h"
#include "Schema/SchemaMigrator.h"
#include "Schema/SettingKeys.h"
#include "Web/SystemControl.h"
#include "Web/UiFolder.h"
#include "Web/WebServices.h"
#include "clsEpollReactor.h"

namespace mikrobase {

namespace {

std::atomic<bool> g_stop{false};
std::atomic<bool> g_restart{false};

void OnSignal(int) { g_stop = true; }

void PrintUsage()
{
    std::printf("usage: mikrobase [--config <file>] [--version] [--help]\n"
                "                 [--sites] [--reset-sites [owner]] [--reset-https]\n"
                "  --config        start-up configuration (default: mikrobase.conf; missing file = defaults)\n"
                "  --sites         print the panel / portal address (host and path) of every owner and exit\n"
                "  --reset-sites   clear the domain and path of every owner (or only of the named owner) and exit;\n"
                "                  the panel is then at /  and the portal at /portal  of the server address\n"
                "  --reset-https   turn HTTPS and the forced redirect off in the configuration file and exit\n");
}

// Waits for a repository call from startup code (never from a reactor thread).
template <typename T, typename Call>
RepositoryResult<T> Await(Call call)
{
    auto promise = std::make_shared<std::promise<RepositoryResult<T>>>();
    std::future<RepositoryResult<T>> future = promise->get_future();
    call([promise](RepositoryResult<T> &&result) { promise->set_value(std::move(result)); });
    return future.get();
}

int IntSetting(const std::map<std::string, std::string> &values, const char *key, int fallback)
{
    auto it = values.find(key);
    if (it == values.end())
        return fallback;
    char *end = nullptr;
    long number = std::strtol(it->second.c_str(), &end, 10);
    return (it->second.empty() || *end != '\0') ? fallback : static_cast<int>(number);
}

// What the web API may ask of the process: the database switch needs RADIUS stopped, the new configuration
// written and a clean restart.
class ProcessControl : public SystemControl
{
public:
    ProcessControl(Database &database, StartupConfig &config, std::string configPath, std::function<void(std::function<void()>)> onReactor,
                   std::function<void()> stopRadius, std::function<bool(std::string &)> startRadius)
        : m_database(database), m_config(config), m_configPath(std::move(configPath)), m_onReactor(std::move(onReactor)),
          m_stopRadius(std::move(stopRadius)), m_startRadius(std::move(startRadius))
    {
    }

    Database &CurrentDatabase() override { return m_database; }
    const StartupConfig &Config() const override { return m_config; }
    std::string ConfigDirectory() const override
    {
        const size_t slash = m_configPath.rfind('/');
        return slash == std::string::npos ? std::string(".") : m_configPath.substr(0, slash);
    }
    bool SaveConfig(const StartupConfig &config, std::string &error) override
    {
        if (!config.Save(m_configPath, error))
            return false;
        m_config = config;
        return true;
    }
    void Quiesce() override { m_onReactor(m_stopRadius); }
    void Resume() override
    {
        m_onReactor([this] {
            std::string error;
            if (!m_startRadius(error))
                std::fprintf(stderr, "cannot start RADIUS again: %s\n", error.c_str());
        });
    }
    void Restart() override
    {
        g_restart = true;
        g_stop = true;
    }

private:
    Database &m_database;
    StartupConfig &m_config;
    std::string m_configPath;
    std::function<void(std::function<void()>)> m_onReactor;
    std::function<void()> m_stopRadius;
    std::function<bool(std::string &)> m_startRadius;
};

int RunSitesCommand(OwnerRepository &owners, bool reset, const std::string &only)
{
    auto listed = Await<std::vector<Owner>>([&](RepositoryCallback<std::vector<Owner>> cb) { owners.List(std::move(cb)); });
    auto sites = Await<std::vector<OwnerSite>>([&](RepositoryCallback<std::vector<OwnerSite>> cb) { owners.ListSites(std::move(cb)); });
    if (!listed.ok || !sites.ok) {
        std::fprintf(stderr, "cannot read the owners: %s\n", (listed.ok ? sites.error : listed.error).c_str());
        return 1;
    }
    bool found = only.empty();
    for (const Owner &owner : listed.value) {
        if (!only.empty() && owner.username != only)
            continue;
        found = true;
        if (reset) {
            auto done = Await<int64_t>([&](RepositoryCallback<int64_t> cb) { owners.ReplaceSites(owner.id, {}, std::move(cb)); });
            if (!done.ok) {
                std::fprintf(stderr, "cannot reset %s: %s\n", owner.username.c_str(), done.error.c_str());
                return 1;
            }
            std::printf("%-20s reset: panel at <any host>/   portal at <any host>/portal\n", owner.username.c_str());
            continue;
        }
        std::string panels, portals;
        for (const OwnerSite &site : sites.value) {
            if (site.ownerId != owner.id)
                continue;
            std::string &list = site.kind == "portal" ? portals : panels;
            list += (list.empty() ? "" : ", ") + (site.host.empty() ? std::string("<any host>") : site.host) + (site.path.empty() ? "/" : site.path);
        }
        std::printf("%-20s panel: %s   portal: %s\n", owner.username.c_str(),
                    panels.empty() ? "<any host>/" : panels.c_str(), portals.empty() ? "<any host>/portal" : portals.c_str());
    }
    if (!found) {
        std::fprintf(stderr, "no owner named '%s'\n", only.c_str());
        return 1;
    }
    return 0;
}

} // namespace

int Application::Main(int argc, char **argv)
{
    std::string configPath = "mikrobase.conf";
    enum class Command { None, Sites, ResetSites, ResetHttps } command = Command::None;
    std::string commandOwner;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--version") == 0 || std::strcmp(argv[i], "-v") == 0) {
            std::printf("%s\n", BuildInfo::Describe().c_str());
            return 0;
        }
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            PrintUsage();
            return 0;
        }
        if (std::strcmp(argv[i], "--sites") == 0) {
            command = Command::Sites;
            continue;
        }
        if (std::strcmp(argv[i], "--reset-sites") == 0) {
            command = Command::ResetSites;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                commandOwner = argv[++i];
            continue;
        }
        if (std::strcmp(argv[i], "--reset-https") == 0) {
            command = Command::ResetHttps;
            continue;
        }
        if (std::strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            configPath = argv[++i];
            continue;
        }
        std::fprintf(stderr, "unknown argument '%s'\n", argv[i]);
        PrintUsage();
        return 2;
    }

    std::string error;
    StartupConfig config;
    if (!config.Load(configPath, error)) {
        std::fprintf(stderr, "configuration error: %s\n", error.c_str());
        return 1;
    }

    if (command == Command::ResetHttps) {
        config.httpsEnabled = false;
        config.forceHttps = false;
        if (!config.Save(configPath, error)) {
            std::fprintf(stderr, "cannot write %s: %s\n", configPath.c_str(), error.c_str());
            return 1;
        }
        std::printf("HTTPS is turned off in %s (the plain HTTP port answers again after the next start)\n", configPath.c_str());
        return 0;
    }

    Database database;
    if (!database.Open(config.database, error)) {
        std::fprintf(stderr, "cannot open the database: %s\n", error.c_str());
        return 1;
    }
    {
        SchemaMigrator migrator(database);
        DatabaseSeeder seeder(database);
        if (!migrator.Migrate(error) || !seeder.Seed(error)) {
            std::fprintf(stderr, "database setup failed: %s\n", error.c_str());
            return 1;
        }
    }

    OwnerRepository owners(database);
    MetricsRepository metrics(database);
    VpnRepository vpn(database);
    if (command == Command::Sites || command == Command::ResetSites)
        return RunSitesCommand(owners, command == Command::ResetSites, commandOwner);
    UserRepository users(database);
    ProfileRepository profiles(database);
    UserProfileRepository userProfiles(database);
    SessionRepository sessions(database);
    RouterRepository routers(database);
    SettingsRepository settings(database);

    auto reloaded = Await<int64_t>([&](RepositoryCallback<int64_t> cb) { routers.Reload(std::move(cb)); });
    if (!reloaded.ok) {
        std::fprintf(stderr, "cannot load the routers: %s\n", reloaded.error.c_str());
        return 1;
    }
    auto stored = Await<std::map<std::string, std::string>>([&](RepositoryCallback<std::map<std::string, std::string>> cb) { settings.GetAll(std::move(cb)); });
    if (!stored.ok) {
        std::fprintf(stderr, "cannot read the settings: %s\n", stored.error.c_str());
        return 1;
    }
    const auto &values = stored.value;

    metrics.SetRadiusInterval(IntSetting(values, SettingKeys::StatsRadiusInterval, 60));
    metrics.SetServerInterval(IntSetting(values, SettingKeys::StatsServerInterval, 5));
    RadiusSettings radiusSettings;
    radiusSettings.authPort = static_cast<uint16_t>(IntSetting(values, SettingKeys::AuthPort, 1812));
    radiusSettings.acctPort = static_cast<uint16_t>(IntSetting(values, SettingKeys::AcctPort, 1813));
    radiusSettings.interimSeconds = IntSetting(values, SettingKeys::InterimSeconds, 60);
    radiusSettings.maxSessionsPerUser = IntSetting(values, SettingKeys::MaxSessionsPerUser, 100);
    radiusSettings.sessionKeepSeconds = static_cast<int64_t>(IntSetting(values, SettingKeys::SessionKeepDays, 90)) * 86400;

    std::signal(SIGINT, OnSignal);
    std::signal(SIGTERM, OnSignal);
    std::signal(SIGPIPE, SIG_IGN);

    // RADIUS lives on one reactor thread
    netrector::EpollReactor reactor(0, 1024);
    std::atomic<bool> reactorStop{false};
    std::thread reactorThread([&] { reactor.run(reactorStop); });
    auto onReactor = [&](std::function<void()> fn) {
        auto done = std::make_shared<std::promise<void>>();
        auto future = done->get_future();
        reactor.post([fn, done] { fn(); done->set_value(); });
        future.get();
    };

    std::unique_ptr<RadiusService> radius;
    bool radiusOk = false;
    onReactor([&] {
        radius = std::make_unique<RadiusService>(&reactor, users, profiles, userProfiles, sessions, routers, radiusSettings);
        radius->SetOwnerRepository(&owners);
        radius->SetMetricsRepository(&metrics);
        radiusOk = radius->Start(error);
    });

    int exitCode = 0;
    std::unique_ptr<ProcessControl> control;
    std::unique_ptr<WebContext> context;
    std::unique_ptr<WebServices> web;
    std::unique_ptr<CloudService> cloud;
    if (!radiusOk) {
        std::fprintf(stderr, "cannot start RADIUS: %s\n", error.c_str());
        exitCode = 1;
    } else {
        context = std::make_unique<WebContext>(owners, users, profiles, userProfiles, sessions, routers, settings, radius.get());
        control = std::make_unique<ProcessControl>(database, config, configPath, onReactor,
                                                   [&] { radius->Stop(); },
                                                   [&](std::string &err) { return radius->Start(err); });
        context->system = control.get();
        context->metrics = &metrics;
        context->vpn = &vpn;
        cloud = std::make_unique<CloudService>(database, control.get(), control->ConfigDirectory() + "/cloud-work");
        cloud->SetOwnerRestoredHook([&context](int64_t ownerId) {
            // the panel addresses and the routers of the restored owner may have changed; its online users are dropped
            context->RefreshSites();
            context->routers.Reload([&context, ownerId](RepositoryResult<int64_t> &&) {
                context->RoutersChanged();
                context->KillOwner(ownerId, "Data restored from a backup");
            });
        });
        context->cloud = cloud.get();
        {
            const int64_t seconds = static_cast<int64_t>(IntSetting(values, SettingKeys::WebSessionMinutes, 10080)) * 60;
            context->ownerTokens.SetTtl(seconds);
            context->userTokens.SetTtl(seconds);
        }

        WebApp::Options webOptions;
        webOptions.listenIp = config.listenIp;
        webOptions.httpPort = static_cast<uint16_t>(IntSetting(values, SettingKeys::WebPort, 8080));
        webOptions.httpsPort = config.httpsEnabled ? static_cast<uint16_t>(config.httpsPort) : 0;
        webOptions.forceHttps = config.forceHttps;
        webOptions.certPath = config.tlsCert;
        webOptions.keyPath = config.tlsKey;

        auto sitesLoaded = Await<std::vector<OwnerSite>>([&](RepositoryCallback<std::vector<OwnerSite>> cb) { owners.ListSites(std::move(cb)); });
        if (sitesLoaded.ok)
            context->sites.Rebuild(sitesLoaded.value);

        web = std::make_unique<WebServices>(*context, webOptions);
        UiFolder panelFolder(config.uiAdminDir.empty() ? UiFolder::ExecutableDirectory() + "/ui/admin" : config.uiAdminDir);
        UiFolder portalFolder(config.uiUserDir.empty() ? UiFolder::ExecutableDirectory() + "/ui/user" : config.uiUserDir);
        if (!panelFolder.Exists())
            std::fprintf(stderr, "warning: the admin panel folder %s does not exist (only the API answers)\n", panelFolder.Root().c_str());
        if (!portalFolder.Exists())
            std::fprintf(stderr, "warning: the user portal folder %s does not exist (only the API answers)\n", portalFolder.Root().c_str());
        web->SetPanelFolder(panelFolder);
        web->SetPortalFolder(portalFolder);
        if (!web->Start(error)) {
            std::fprintf(stderr, "cannot start the web servers: %s\n", error.c_str());
            exitCode = 1;
        } else {
            std::printf("%s\n", BuildInfo::Describe().c_str());
            std::printf("RADIUS: auth %u, accounting %u\n", radiusSettings.authPort, radiusSettings.acctPort);
            std::printf("Web: http://%s:%u/ (owner panel)   http://%s:%u/portal/ (user portal)\n", config.listenIp.c_str(),
                        webOptions.httpPort, config.listenIp.c_str(), webOptions.httpPort);
            auto admin = Await<std::optional<Owner>>([&](RepositoryCallback<std::optional<Owner>> cb) { owners.FindByUsername("admin", std::move(cb)); });
            if (admin.ok && admin.value && admin.value->defaultPassword)
                std::printf("NOTE: the main owner still has the default login admin / admin. Please change the password in the panel.\n");
            std::fflush(stdout);
            cloud->Start();
            while (!g_stop)
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            std::printf("stopping...\n");
        }
    }

    // stop in the opposite order: backups (a running one finishes first), web (no new API calls), RADIUS, reactor, database
    if (cloud)
        cloud->Stop();
    if (web)
        web->Stop();
    if (radius)
        onReactor([&] { radius->Stop(); });
    reactorStop = true;
    reactor.wake();
    reactorThread.join();
    radius.reset();
    web.reset();
    cloud.reset();
    context.reset();
    control.reset();
    database.Close();
    if (g_restart && exitCode == 0) {
        std::printf("restarting...\n");
        std::fflush(stdout);
        execv("/proc/self/exe", argv);
        std::fprintf(stderr, "cannot restart: %s (start MikroBase again by hand)\n", std::strerror(errno));
        return 1;
    }
    return exitCode;
}

} // namespace mikrobase
