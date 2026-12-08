#include "RadiusService.h"

#include <ctime>

namespace mikrobase {

RadiusService::RadiusService(netrector::EpollReactor *reactor, UserRepository &users, ProfileRepository &profiles,
                             UserProfileRepository &userProfiles, SessionRepository &sessions, RouterRepository &routers,
                             const RadiusSettings &settings)
    : m_context(reactor, users, profiles, userProfiles, sessions, routers, settings),
      m_server(reactor),
      m_terminator(m_context),
      m_auth(m_context, m_terminator),
      m_accounting(m_context, m_terminator),
      m_switcher(m_context, m_terminator),
      m_monitor(m_context, m_terminator, m_switcher)
{
}

RadiusService::~RadiusService()
{
    Stop();
}

bool RadiusService::Start(std::string &error)
{
    if (m_started)
        return true;
    if (!*m_context.alive)
        m_context.alive = std::make_shared<bool>(true);    // after a Stop(): late callbacks of the old run stay dropped

    m_server.setAuthenticationPort(m_context.settings.authPort);
    m_server.setAccountingPort(m_context.settings.acctPort);
    m_server.setBindAddress(m_context.settings.bindAddress.c_str());
    m_server.SeRequestCallback(&RadiusService::OnRequest, this);
    SyncRouters();

    if (!m_server.Start()) {
        error = "cannot bind the RADIUS ports " + std::to_string(m_context.settings.authPort) + " / " +
                std::to_string(m_context.settings.acctPort);
        return false;
    }
    m_monitor.Start();
    m_started = true;
    LoadRouterStats();
    RestoreSessions();
    return true;
}

void RadiusService::Stop()
{
    if (!m_started)
        return;
    m_started = false;
    m_monitor.FlushStats();
    m_monitor.FlushTraffic();
    m_monitor.SaveHistory(static_cast<int64_t>(std::time(nullptr)));
    *m_context.alive = false;       // database callbacks that come later are dropped
    m_monitor.Stop();
    m_server.Stop();
}

void RadiusService::LoadRouterStats()
{
    m_context.routers.LoadStats([this](RepositoryResult<std::vector<RouterStats>> &&rows) {
        if (rows.ok)
            m_context.routerStats.Load(rows.value);
    });
}

void RadiusService::RoutersChanged()
{
    m_context.Post([this] { SyncRouters(); });
}

size_t RadiusService::KillUser(int64_t userId, const std::string &cause)
{
    return m_terminator.KillUser(userId, cause);
}

void RadiusService::KillUserAsync(int64_t userId, const std::string &cause)
{
    m_context.Post([this, userId, cause] { m_terminator.KillUser(userId, cause); });
}

void RadiusService::KillOwnerAsync(int64_t ownerId, const std::string &cause)
{
    m_context.Post([this, ownerId, cause] { m_terminator.KillOwner(ownerId, cause); });
}

void RadiusService::ProfileRemovedAsync(int64_t userId, int64_t userProfileId)
{
    m_context.Post([this, userId, userProfileId] { m_switcher.Removed(userId, userProfileId, "Admin-Reset"); });
}

void RadiusService::KillSessionAsync(int64_t routerId, const std::string &acctSessionId, const std::string &cause,
                                     int64_t sessionDbId)
{
    m_context.Post([this, routerId, acctSessionId, cause, sessionDbId] {
        if (!m_terminator.Kill(routerId, acctSessionId, cause) && sessionDbId != 0)
            m_context.sessions.CloseById(sessionDbId, cause, [](RepositoryResult<int64_t> &&) {});
    });
}

void RadiusService::SyncRouters()
{
    std::set<std::string> wanted;
    bool hasDefault = false;
    for (const auto &router : m_context.routers.Cache().All()) {
        if (router->address == Router::AnyAddress) {
            // the router for every address that has no router of its own (libEZRadius default RAS)
            hasDefault = m_server.RASList()->SetDefaultRAS(router->secret.c_str());
            continue;
        }
        if (m_server.RASList()->SetRAS(router->secret.c_str(), router->address.c_str()))
            wanted.insert(router->address);
    }
    if (!hasDefault)
        m_server.RASList()->ClearDefaultRAS();
    for (const std::string &old : m_rasAddresses) {
        if (!wanted.count(old))
            m_server.RASList()->removeRASByIP(old.c_str());
    }
    m_rasAddresses.swap(wanted);
}

void RadiusService::RestoreSessions()
{
    m_context.sessions.LoadActive([this](RepositoryResult<std::vector<SessionRecord>> &&loaded) {
        if (!loaded.ok)
            return;
        auto records = std::make_shared<std::vector<SessionRecord>>(std::move(loaded.value));
        m_context.Post([this, records] {
            for (const SessionRecord &record : *records)
                m_accounting.Restore(record);
        });
    });
}

void RadiusService::OnRequest(RADIUSPacketTypeCodes type, RadiusPacket &request, EZRadiusClientIdentify &from,
                              EZRadiusServer *, void *self)
{
    RadiusService *service = static_cast<RadiusService *>(self);
    std::shared_ptr<const Router> router = service->m_context.routers.Cache().Find(from.IPAddressDescription());
    if (!router)
        return;

    if (type == ACCESS_REQUEST)
        service->m_auth.Handle(request, from, router);
    else if (type == ACCOUNTING_REQUEST)
        service->m_accounting.Handle(request, from, router);
}

} // namespace mikrobase
