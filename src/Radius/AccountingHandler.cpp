#include "AccountingHandler.h"

#include <arpa/inet.h>
#include <ctime>
#include <optional>

#include "EZResponse.h"

namespace mikrobase {

namespace {

// Framed-IP-Address, or else Framed-IPv6-Address (RFC 6911, attribute 168, 16 bytes).
std::string FramedIp(RadiusPacket &request)
{
    const std::string ipv4 = request.getAttribute(FRAMED_IP_ADDRESS).strValue;
    if (!ipv4.empty())
        return ipv4;
    const AttrValue ipv6 = request.getAttribute(static_cast<RADIUSAttribute>(168));
    char text[INET6_ADDRSTRLEN];
    if (ipv6.strValue.size() == 16 && inet_ntop(AF_INET6, ipv6.strValue.data(), text, sizeof(text)))
        return text;
    return std::string();
}
enum AcctStatus { AcctStart = 1, AcctStop = 2, AcctInterim = 3 };

int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }

const char *TerminateCauseName(uint32_t code)
{
    switch (code) {
    case 1: return "User-Request";
    case 2: return "Lost-Carrier";
    case 3: return "Lost-Service";
    case 4: return "Idle-Timeout";
    case 5: return "Session-Timeout";
    case 6: return "Admin-Reset";
    case 7: return "Admin-Reboot";
    case 8: return "Port-Error";
    case 9: return "NAS-Error";
    case 10: return "NAS-Request";
    case 11: return "NAS-Reboot";
    default: return "";
    }
}
}

struct AccountingHandler::Report
{
    std::shared_ptr<const Router> router;
    int status = 0;
    std::string username;
    std::string acctSessionId;
    std::string nasIp;
    std::string framedIp;
    std::string callingStationId;
    int64_t download = 0;       // totals, Acct-Output-Octets (+ gigawords)
    int64_t upload = 0;         // Acct-Input-Octets
    std::string terminateCause;
    bool hasCounters = false;
};

static int64_t Total(RadiusPacket &request, RADIUSAttribute octets, RADIUSAttribute gigawords, bool &present)
{
    AttrValue o = request.getAttribute(octets);
    AttrValue g = request.getAttribute(gigawords);
    if (o.valid || g.valid)
        present = true;
    return static_cast<int64_t>(o.intValue) + (static_cast<int64_t>(g.intValue) << 32);
}

void AccountingHandler::Handle(RadiusPacket &request, EZRadiusClientIdentify &from, const std::shared_ptr<const Router> &router)
{
    EZResponse response;
    response.Send(ACCOUNTING_RESPONSE, &from);
    m_context.routerStats.Count(router->id, router->ownerId, RouterStatsRegistry::Counter::AcctRequest);

    AttrValue status = request.getAttribute(ACCT_STATUS_TYPE);
    if (!status.valid) {
        m_context.routerStats.Count(router->id, router->ownerId, RouterStatsRegistry::Counter::BadRequest);
        return;
    }
    const int type = static_cast<int>(status.intValue);
    if (type != AcctStart && type != AcctStop && type != AcctInterim)
        return;     // Accounting-On / Off and others carry no session of ours

    auto report = std::make_shared<Report>();
    report->router = router;
    report->status = type;
    report->username = request.getAttribute(USER_NAME).strValue;
    report->acctSessionId = request.getAttribute(ACCT_SESSION_ID).strValue;
    report->nasIp = from.IPAddressDescription();
    report->framedIp = FramedIp(request);
    report->callingStationId = request.getAttribute(CALLING_STATION_ID).strValue;
    report->upload = Total(request, ACCT_INPUT_OCTETS, ACCT_INPUT_GIGAWORDS, report->hasCounters);
    report->download = Total(request, ACCT_OUTPUT_OCTETS, ACCT_OUTPUT_GIGAWORDS, report->hasCounters);
    AttrValue cause = request.getAttribute(ACCT_TERMINATE_CAUSE);
    if (cause.valid) {
        report->terminateCause = TerminateCauseName(cause.intValue);
        if (report->terminateCause.empty())
            report->terminateCause = "Cause-" + std::to_string(cause.intValue);
    }
    if (report->acctSessionId.empty() || report->username.empty()) {
        m_context.routerStats.Count(router->id, router->ownerId, RouterStatsRegistry::Counter::BadRequest);
        return;
    }

    const int64_t routerId = router->id;
    OnlineSession *session = m_context.table.Find(routerId, report->acctSessionId);

    if (type == AcctStop) {
        Stop(*report);
        return;
    }

    if (session) {
        session->nasIp = report->nasIp;
        if (type == AcctStart)
            return;                     // a repeated Start
        Update(*session, *report);
        return;
    }

    SessionTable::Killed *killed = m_context.table.FindKilled(routerId, report->acctSessionId);
    if (killed) {
        // a session we disconnected: its router still reports; charge the bytes, do not bring it back
        int64_t downloadDelta = 0, uploadDelta = 0;
        killed->session.ApplyTotals(report->download, report->upload, downloadDelta, uploadDelta);
        Charge(killed->session, downloadDelta, uploadDelta);
        return;
    }
    Create(report);
}

void AccountingHandler::Create(const std::shared_ptr<Report> &report)
{
    const int64_t ownerId = report->router->ownerId;
    m_context.users.FindByUsername(ownerId, report->username, [this, report](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok || !found.value)
            return;
        auto user = std::make_shared<User>(std::move(*found.value));
        m_context.userProfiles.FindCurrent(user->id, Now(), [this, report, user](RepositoryResult<std::optional<UserProfile>> &&current) {
            std::optional<UserProfile> userProfile;
            if (current.ok)
                userProfile = std::move(current.value);
            m_context.Post([this, report, user, userProfile] {
                if (m_context.table.Find(report->router->id, report->acctSessionId))
                    return;     // another packet created it meanwhile
                if (m_context.table.FindKilled(report->router->id, report->acctSessionId))
                    return;

                OnlineSession session;
                session.ownerId = user->ownerId;
                session.userId = user->id;
                session.router = report->router;
                session.username = user->username;
                session.acctSessionId = report->acctSessionId;
                session.nasIp = report->nasIp;
                session.framedIp = report->framedIp;
                session.callingStationId = report->callingStationId;
                session.startedAt = Now();
                session.lastUpdate = session.startedAt;
                if (userProfile) {
                    session.userProfileId = userProfile->id;
                    session.remainingDownload = userProfile->downloadRemaining;
                    session.remainingUpload = userProfile->uploadRemaining;
                    session.remainingTotal = userProfile->totalRemaining;
                    session.expiresAt = userProfile->expiresAt;
                }

                SessionRecord record;
                record.ownerId = session.ownerId;
                record.userId = session.userId;
                record.routerId = report->router->id;
                record.username = session.username;
                record.acctSessionId = session.acctSessionId;
                record.framedIp = session.framedIp;
                record.callingStationId = session.callingStationId;
                record.startedAt = session.startedAt;
                m_context.sessions.Insert(record, [this, report](RepositoryResult<int64_t> &&inserted) {
                    if (!inserted.ok)
                        return;
                    const int64_t dbId = inserted.value;
                    m_context.Post([this, report, dbId] {
                        if (OnlineSession *live = m_context.table.Find(report->router->id, report->acctSessionId))
                            live->dbId = dbId;
                    });
                });

                OnlineSession &stored = m_context.table.Add(std::move(session));
                if (report->status == AcctInterim && report->hasCounters)
                    Update(stored, *report);        // joined late: the bytes so far are charged
            });
        });
    });
}

void AccountingHandler::Update(OnlineSession &session, const Report &report)
{
    session.lastUpdate = Now();
    if (!report.hasCounters)
        return;
    int64_t downloadDelta = 0, uploadDelta = 0;
    session.ApplyTotals(report.download, report.upload, downloadDelta, uploadDelta);
    Charge(session, downloadDelta, uploadDelta);
}

void AccountingHandler::Charge(OnlineSession &session, int64_t downloadDelta, int64_t uploadDelta)
{
    if (!session.router)
        return;
    m_context.sessions.UpdateAccounting(session.router->id, session.acctSessionId, session.downloadTotal, session.uploadTotal,
                                        [](RepositoryResult<int64_t> &&) {});
    if (session.userProfileId != 0 && (downloadDelta > 0 || uploadDelta > 0))
        m_context.userProfiles.AddUsage(session.userProfileId, downloadDelta, uploadDelta, [](RepositoryResult<int64_t> &&) {});
    m_context.AddTraffic(session.ownerId, downloadDelta, uploadDelta);
}

void AccountingHandler::Stop(const Report &report)
{
    const int64_t routerId = report.router->id;
    OnlineSession session;
    std::string cause = report.terminateCause;
    bool rowClosed = false;

    if (m_context.table.Remove(routerId, report.acctSessionId, &session)) {
        // the normal end
    } else {
        SessionTable::Killed killed;
        if (!m_context.table.RemoveKilled(routerId, report.acctSessionId, &killed))
            return;                         // unknown session: nothing to close
        session = std::move(killed.session);
        cause = killed.cause;               // our reason is more useful than the router's
        rowClosed = killed.rowClosed;
    }

    if (report.hasCounters) {
        int64_t downloadDelta = 0, uploadDelta = 0;
        session.ApplyTotals(report.download, report.upload, downloadDelta, uploadDelta);
        if (session.userProfileId != 0 && (downloadDelta > 0 || uploadDelta > 0))
            m_context.userProfiles.AddUsage(session.userProfileId, downloadDelta, uploadDelta, [](RepositoryResult<int64_t> &&) {});
        m_context.AddTraffic(session.ownerId, downloadDelta, uploadDelta);
    }
    if (!rowClosed)
        m_terminator.CloseRow(session, cause);
    else if (session.router)
        m_context.sessions.UpdateClosedBytes(session.router->id, session.acctSessionId, session.downloadTotal, session.uploadTotal,
                                             [](RepositoryResult<int64_t> &&) {});
}

void AccountingHandler::Restore(const SessionRecord &record)
{
    std::shared_ptr<const Router> router = m_context.routers.Cache().FindById(record.routerId);
    if (!router) {
        // router deleted or disabled meanwhile: nothing can be disconnected, and the row would stay "online" forever
        m_context.sessions.Close(record.routerId, record.acctSessionId, record.downloadBytes, record.uploadBytes, "Lost-Session",
                                 [](RepositoryResult<int64_t> &&) {});
        return;
    }

    OnlineSession session;
    session.dbId = record.id;
    session.ownerId = record.ownerId;
    session.userId = record.userId;
    session.router = router;
    session.username = record.username;
    session.acctSessionId = record.acctSessionId;
    session.framedIp = record.framedIp;
    session.callingStationId = record.callingStationId;
    session.startedAt = record.startedAt;
    session.lastUpdate = record.lastUpdate;
    session.downloadTotal = record.downloadBytes;
    session.uploadTotal = record.uploadBytes;
    if (router->address != Router::AnyAddress)
        session.nasIp = router->address;    // for the any-address router the next packet tells the real address

    auto stored = std::make_shared<OnlineSession>(std::move(session));
    m_context.userProfiles.FindCurrent(record.userId, Now(), [this, stored](RepositoryResult<std::optional<UserProfile>> &&current) {
        if (current.ok && current.value) {
            stored->userProfileId = current.value->id;
            stored->remainingDownload = current.value->downloadRemaining;
            stored->remainingUpload = current.value->uploadRemaining;
            stored->remainingTotal = current.value->totalRemaining;
            stored->expiresAt = current.value->expiresAt;
        }
        m_context.Post([this, stored] {
            if (!m_context.table.Find(stored->router->id, stored->acctSessionId))
                m_context.table.Add(*stored);
        });
    });
}

} // namespace mikrobase
