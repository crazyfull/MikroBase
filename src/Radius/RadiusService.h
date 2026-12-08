#ifndef MIKROBASE_RADIUSSERVICE_H
#define MIKROBASE_RADIUSSERVICE_H

#include <memory>
#include <set>
#include <string>

#include "AccountingHandler.h"
#include "AuthHandler.h"
#include "EZRadiusServer.h"
#include "ExpiryMonitor.h"
#include "RadiusContext.h"
#include "SessionTerminator.h"

namespace mikrobase {

// The RADIUS part of MikroBase: one EZRadiusServer (Access on one port, Accounting on another) on the reactor,
// the handlers, the expiry timer and the online list.
//
// Everything runs on the reactor thread: call Start() / Stop() / KillUser() from it (reactor->post from elsewhere).
// RouterRepository changes must be followed by RoutersChanged() so the list of known routers (RAS list) follows.
class RadiusService
{
public:
    RadiusService(netrector::EpollReactor *reactor, UserRepository &users, ProfileRepository &profiles,
                  UserProfileRepository &userProfiles, SessionRepository &sessions, RouterRepository &routers,
                  const RadiusSettings &settings);
    ~RadiusService();
    RadiusService(const RadiusService &) = delete;
    RadiusService &operator=(const RadiusService &) = delete;

    // Binds the ports, loads the routers into the RAS list and restores the sessions that were online at the last stop.
    bool Start(std::string &error);
    void Stop();
    bool IsStarted() const { return m_started; }

    // Thread safe: refreshes the RAS list from the router cache on the reactor thread.
    void RoutersChanged();

    // Thread safe versions for the web API: the work is done on the reactor thread.
    void KillUserAsync(int64_t userId, const std::string &cause);
    void SetMetricsRepository(MetricsRepository *metrics) { m_context.metrics = metrics; }   // before Start()
    void SetOwnerRepository(OwnerRepository *owners) { m_context.owners = owners; }   // before Start()
    void ProfileRemovedAsync(int64_t userId, int64_t userProfileId);
    void KillOwnerAsync(int64_t ownerId, const std::string &cause);
    // sessionDbId: when the session is not online in memory (a zombie row), its history row is closed by this id.
    void KillSessionAsync(int64_t routerId, const std::string &acctSessionId, const std::string &cause, int64_t sessionDbId = 0);

    // Disconnects every online session of a user (disable, delete, new profile ...). Value: how many.
    size_t KillUser(int64_t userId, const std::string &cause);

    size_t OnlineCount() const { return m_context.table.Size(); }
    SessionTable &Table() { return m_context.table; }
    ExpiryMonitor &Monitor() { return m_monitor; }
    // Counters of the routers (thread safe); Reset(0) = all routers.
    RouterStatsRegistry &Stats() { return m_context.routerStats; }
    EZRadiusServer &Server() { return m_server; }

private:
    static void OnRequest(RADIUSPacketTypeCodes type, RadiusPacket &request, EZRadiusClientIdentify &from,
                          EZRadiusServer *server, void *self);
    void SyncRouters();
    void LoadRouterStats();
    void RestoreSessions();

    RadiusContext m_context;
    EZRadiusServer m_server;
    SessionTerminator m_terminator;
    ProfileSwitcher m_switcher;
    AuthHandler m_auth;
    AccountingHandler m_accounting;
    ExpiryMonitor m_monitor;
    std::set<std::string> m_rasAddresses;
    bool m_started = false;
};

} // namespace mikrobase

#endif // MIKROBASE_RADIUSSERVICE_H
