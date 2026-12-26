// Tests of the RADIUS part: the policy and the session list, then a real RadiusService on the loopback
// (PAP / CHAP / MS-CHAPv2, accounting, shared_users, quota) with a fake router that listens for Disconnect-Requests.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "Database/Database.h"
#include "EZCoA.h"
#include "EZRadiusClient.h"
#include "Radius/AccessPolicy.h"
#include "Radius/RadiusService.h"
#include "Radius/SessionTable.h"
#include "Repositories/OwnerRepository.h"
#include "Schema/DatabaseSeeder.h"
#include "Schema/SchemaMigrator.h"
#include "clsEpollReactor.h"

using namespace mikrobase;

static int g_failures = 0;

static void Check(bool condition, const std::string &what)
{
    std::printf("[%s] %s\n", condition ? " ok " : "FAIL", what.c_str());
    if (!condition)
        ++g_failures;
}

template <typename T, typename Call>
static RepositoryResult<T> Await(Call call)
{
    auto promise = std::make_shared<std::promise<RepositoryResult<T>>>();
    std::future<RepositoryResult<T>> future = promise->get_future();
    call([promise](RepositoryResult<T> &&result) { promise->set_value(std::move(result)); });
    return future.get();
}

static bool WaitUntil(const std::function<bool()> &condition, int milliseconds = 4000)
{
    for (int waited = 0; waited < milliseconds; waited += 20) {
        if (condition())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return condition();
}

// ---------------------------------------------------------------- pure parts

static void TestPolicy()
{
    User user;
    Profile profile;
    profile.validitySeconds = 3600;
    UserProfile up;
    const int64_t now = 1000000;

    up.status = UserProfileStatus::Waiting;
    AccessDecision d = AccessPolicy::Evaluate(user, up, profile, now);
    Check(d.allowed && d.startProfile && d.expiresAt == now + 3600, "waiting profile: allowed, starts, expiry = now + validity");

    up.status = UserProfileStatus::Active;
    up.expiresAt = now + 10;
    d = AccessPolicy::Evaluate(user, up, profile, now);
    Check(d.allowed && !d.startProfile && d.expiresAt == now + 10, "active profile: allowed");

    up.expiresAt = now;
    d = AccessPolicy::Evaluate(user, up, profile, now);
    Check(!d.allowed && d.expiredByTime, "active profile past its expiry: refused, flagged as expired by time");

    up.expiresAt = 0;
    up.downloadRemaining = 0;
    Check(!AccessPolicy::Evaluate(user, up, profile, now).allowed, "no download left: refused");
    up.downloadRemaining = UserProfile::Unlimited;
    up.uploadRemaining = 0;
    Check(!AccessPolicy::Evaluate(user, up, profile, now).allowed, "no upload left: refused");
    up.uploadRemaining = UserProfile::Unlimited;
    Check(AccessPolicy::Evaluate(user, up, profile, now).allowed, "unlimited amounts are allowed");

    user.enable = false;
    Check(!AccessPolicy::Evaluate(user, up, profile, now).allowed, "disabled user: refused");
    user.enable = true;
    up.status = UserProfileStatus::Expired;
    Check(!AccessPolicy::Evaluate(user, up, profile, now).allowed, "expired profile: refused");
}

static void TestSessionTable()
{
    SessionTable table;
    auto router = std::make_shared<Router>();
    router->id = 7;
    auto make = [&](const std::string &id, int64_t user, int64_t started) {
        OnlineSession s;
        s.router = router;
        s.acctSessionId = id;
        s.userId = user;
        s.startedAt = started;
        return s;
    };
    table.Add(make("a", 1, 100));
    table.Add(make("b", 1, 50));
    table.Add(make("c", 2, 10));
    Check(table.Size() == 3 && table.CountByUser(1) == 2, "sessions are counted per user");
    Check(table.ByUser(1).front()->acctSessionId == "b", "ByUser lists the oldest first");
    table.Add(make("a", 1, 100));
    Check(table.Size() == 3, "same key replaces the session");
    Check(table.Remove(7, "b") && table.CountByUser(1) == 1 && !table.Remove(7, "b"), "Remove");

    OnlineSession s = make("k", 3, 1);
    table.AddKilled(s, "x", 100);
    Check(table.FindKilled(7, "k") != nullptr && table.PruneKilled(99).empty() && table.PruneKilled(100).size() == 1 &&
              table.FindKilled(7, "k") == nullptr,
          "killed entries are kept until their time");

    OnlineSession usage;
    usage.userProfileId = 1;
    usage.remainingDownload = 1000;
    int64_t dd = 0, du = 0;
    usage.ApplyTotals(300, 50, dd, du);
    usage.ApplyTotals(500, 60, dd, du);
    Check(dd == 200 && du == 10 && usage.remainingDownload == 500, "ApplyTotals takes increments");
    usage.ApplyTotals(40, 0, dd, du);
    Check(dd == 40 && usage.remainingDownload == 460, "a counter that went back is a new count");
    std::string cause;
    usage.remainingDownload = 0;
    Check(usage.MustEnd(0, cause) && cause == "Download-Limit", "no download left ends the session");
}

// ---------------------------------------------------------------- service test

struct Reply
{
    bool ok = false;
    RADIUSPacketTypeCodes type = ACCESS_REJECT;
    std::string message;
    uint32_t interim = 0;
    uint32_t timeout = 0;
    bool serverVerified = false;
};

class Harness
{
public:
    netrector::EpollReactor reactor{0, 256};
    std::thread thread;
    std::atomic<bool> stop{false};
    std::unique_ptr<EZCoA> nas;
    std::mutex mutex;
    std::vector<std::string> disconnects;     // "user/session"

    Harness() { thread = std::thread([this] { reactor.run(stop); }); }
    ~Harness()
    {
        Run([this] { nas.reset(); });
        stop = true;
        reactor.wake();
        thread.join();
    }

    void Run(std::function<void()> fn)
    {
        auto done = std::make_shared<std::promise<void>>();
        auto future = done->get_future();
        reactor.post([fn, done] {
            fn();
            done->set_value();
        });
        future.get();
    }

    void StartNas(uint16_t coaPort)
    {
        Run([this, coaPort] {
            EZClientSettings settings;
            settings.Host = "127.0.0.1";
            settings.Secret = "coasecret";
            settings.CoAPort = coaPort;
            nas = std::make_unique<EZCoA>(&reactor, settings);
            nas->SetGetRequests(
                [](RADIUSPacketTypeCodes type, RadiusPacket &request, EZResponse &, void *self) {
                    auto *harness = static_cast<Harness *>(self);
                    std::lock_guard<std::mutex> lock(harness->mutex);
                    harness->disconnects.push_back(request.getAttribute(USER_NAME).strValue + "/" +
                                                   request.getAttribute(ACCT_SESSION_ID).strValue);
                    return type == DISCONNECT_REQUEST ? DISCONNECT_ACK : COA_ACK;
                },
                this);
            nas->Start();
        });
    }

    size_t DisconnectCount()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return disconnects.size();
    }

    std::string Disconnect(size_t index)
    {
        std::lock_guard<std::mutex> lock(mutex);
        return index < disconnects.size() ? disconnects[index] : "";
    }

    Reply Send(RADIUSClientRequestType type, uint16_t authPort, uint16_t acctPort, std::function<void(EZRadiusClient &)> build)
    {
        auto promise = std::make_shared<std::promise<Reply>>();
        auto future = promise->get_future();
        reactor.post([this, type, authPort, acctPort, build, promise] {
            EZClientSettings settings;
            settings.Host = "127.0.0.1";
            settings.Secret = "testing";
            settings.AuthenticationPort = authPort;
            settings.AccountingPort = acctPort;
            settings.TimeOut = 1500;
            auto *client = new EZRadiusClient(&reactor, settings);
            build(*client);
            const bool started = client->Send(type, [this, promise](EZRadiusClient &c, EZResult result) {
                Reply reply;
                reply.ok = result == EZResult::OK;
                reply.type = c.GetResponseType();
                reply.message = c.GetAttribute(REPLY_MESSAGE).strValue;
                reply.interim = c.GetAttribute(ACCT_INTERIM_INTERVAL).intValue;
                reply.timeout = c.GetAttribute(SESSION_TIMEOUT).intValue;
                reply.serverVerified = c.MSCHAPv2ServerVerified();
                EZRadiusClient *self = &c;
                reactor.post([self] { delete self; });
                promise->set_value(reply);
            });
            if (!started) {
                delete client;
                promise->set_value(Reply());
            }
        });
        return future.get();
    }
};

static uint16_t kAuth = 41812, kAcct = 41813, kCoa = 41799;

static Reply Access(Harness &h, const std::string &user, const std::string &password, const std::string &method = "pap")
{
    return h.Send(C_ACCESS_REQUEST, kAuth, kAcct, [&](EZRadiusClient &c) {
        if (method == "mschapv2") {
            c.AddMSCHAPv2(user.c_str(), password.c_str());
        } else {
            c.AddAttribute(USER_NAME, user.c_str());
            c.AddAttribute(method == "chap" ? CHAP_PASSWORD : USER_PASSWORD, password.c_str());
        }
    });
}

static Reply Acct(Harness &h, int status, const std::string &user, const std::string &session, uint32_t input, uint32_t output)
{
    return h.Send(C_ACCOUNTING_REQUEST, kAuth, kAcct, [&](EZRadiusClient &c) {
        c.AddAttribute(ACCT_STATUS_TYPE, static_cast<uint32_t>(status));
        c.AddAttribute(USER_NAME, user.c_str());
        c.AddAttribute(ACCT_SESSION_ID, session.c_str());
        c.AddAttribute(ACCT_INPUT_OCTETS, input);
        c.AddAttribute(ACCT_OUTPUT_OCTETS, output);
    });
}

static void TestService()
{
    char path[] = "/tmp/mikrobase-radius-XXXXXX";
    int fd = mkstemp(path);
    if (fd >= 0)
        close(fd);
    DatabaseConfig config;
    config.sqlitePath = path;
    Database db;
    std::string error;
    if (!db.Open(config, error)) {
        Check(false, "open database: " + error);
        return;
    }
    SchemaMigrator migrator(db);
    DatabaseSeeder seeder(db);
    Check(migrator.Migrate(error) && seeder.Seed(error), "database ready: " + error);

    UserRepository users(db);
    ProfileRepository profiles(db);
    UserProfileRepository userProfiles(db);
    SessionRepository sessions(db);
    RouterRepository routers(db);
    OwnerRepository owners(db);

    auto admin = Await<std::optional<Owner>>([&](auto cb) { owners.FindByUsername("admin", cb); });
    const int64_t ownerId = admin.value->id;

    Router router;
    router.ownerId = ownerId;
    router.name = "test";
    router.address = "127.0.0.1";
    router.secret = "testing";
    router.coaPort = kCoa;
    router.coaSecret = "coasecret";
    Check(Await<int64_t>([&](auto cb) { routers.Create(router, cb); }).ok, "router created");

    Profile profile;
    profile.ownerId = ownerId;
    profile.name = "p1";
    profile.validitySeconds = 3600;
    profile.downloadLimit = 1000;
    profile.rateLimit = "5M/5M";
    const int64_t profileId = Await<int64_t>([&](auto cb) { profiles.Create(profile, cb); }).value;

    User alice;
    alice.ownerId = ownerId;
    alice.username = "alice";
    alice.password = "pw1";
    const int64_t aliceId = Await<int64_t>([&](auto cb) { users.Create(alice, cb); }).value;
    User bob = alice;
    bob.username = "bob";
    Await<int64_t>([&](auto cb) { users.Create(bob, cb); });
    User carol = alice;
    carol.username = "carol";
    carol.enable = false;
    const int64_t carolId = Await<int64_t>([&](auto cb) { users.Create(carol, cb); }).value;
    Check(Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerId, aliceId, profileId, cb); }).ok, "profile given to alice");
    Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerId, carolId, profileId, cb); });

    Harness h;
    h.StartNas(kCoa);

    RadiusSettings settings;
    settings.authPort = kAuth;
    settings.acctPort = kAcct;
    settings.interimSeconds = 60;
    std::unique_ptr<RadiusService> service;
    bool started = false;
    h.Run([&] {
        service = std::make_unique<RadiusService>(&h.reactor, users, profiles, userProfiles, sessions, routers, settings);
        started = service->Start(error);
    });
    Check(started, "RADIUS service started: " + error);
    if (!started)
        return;

    auto online = [&]() {
        size_t count = 0;
        h.Run([&] { count = service->OnlineCount(); });
        return count;
    };
    auto remaining = [&]() {
        auto all = Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(aliceId, cb); });
        return !all.value.empty() ? all.value[0].downloadRemaining : -2;
    };

    // ---- Access-Request
    Reply r = Access(h, "alice", "pw1");
    Check(r.ok && r.type == ACCESS_ACCEPT, "PAP with the right password is accepted");
    Check(r.interim == 60, "Acct-Interim-Interval is sent");
    Check(r.timeout > 3500 && r.timeout <= 3600, "Session-Timeout is the validity of the profile");
    r = Access(h, "alice", "wrong");
    Check(r.ok && r.type == ACCESS_REJECT, "wrong password is rejected");
    r = Access(h, "nobody", "pw1");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "Authentication failed", "unknown user is rejected without telling it");
    r = Access(h, "alice", "pw1", "chap");
    Check(r.ok && r.type == ACCESS_ACCEPT, "CHAP is accepted");
    r = Access(h, "alice", "pw1", "mschapv2");
    Check(r.ok && r.type == ACCESS_ACCEPT && r.serverVerified, "MS-CHAPv2 is accepted and the server proves itself");
    r = Access(h, "alice", "bad", "mschapv2");
    Check(r.ok && r.type == ACCESS_REJECT, "MS-CHAPv2 with a wrong password is rejected");
    r = Access(h, "bob", "pw1");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "No active profile", "user without a profile is rejected");
    r = Access(h, "carol", "pw1");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "Account disabled", "disabled user is rejected");
    r = Access(h, "carol", "bad");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "Authentication failed", "disabled state is not told without the password");

    // ---- accounting
    r = Acct(h, 1, "alice", "s1", 0, 0);
    Check(r.ok && r.type == ACCOUNTING_RESPONSE, "Accounting-Start is answered");
    Check(WaitUntil([&] { return online() == 1; }), "the session is online");
    r = Acct(h, 3, "alice", "s1", 100, 300);
    Check(r.ok && r.type == ACCOUNTING_RESPONSE, "Interim-Update is answered");
    Check(WaitUntil([&] { return remaining() == 700; }), "the download left is 700 after 300 bytes");
    auto list = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.ListByUser(ownerId, aliceId, 10, cb); });
    Check(list.ok && list.value.size() == 1 && list.value[0].downloadBytes == 300 && list.value[0].uploadBytes == 100 &&
              list.value[0].active,
          "the session row holds the totals");

    // ---- shared_users = 1: the new login is accepted, the oldest session is disconnected
    r = Access(h, "alice", "pw1");
    Check(r.ok && r.type == ACCESS_ACCEPT, "a second login is accepted although shared_users is 1");
    Check(WaitUntil([&] { return h.DisconnectCount() == 1; }), "the router got a Disconnect-Request");
    Check(h.Disconnect(0) == "alice/s1", "...for the oldest session");
    Check(online() == 0, "the killed session left the online list at once");

    const unsigned char ipv6[16] = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x02};
    r = h.Send(C_ACCOUNTING_REQUEST, kAuth, kAcct, [&](EZRadiusClient &c) {
        c.AddAttribute(ACCT_STATUS_TYPE, static_cast<uint32_t>(1));
        c.AddAttribute(USER_NAME, "alice");
        c.AddAttribute(ACCT_SESSION_ID, "s2");
        c.AddRawAttribute(static_cast<RADIUSAttribute>(168), ipv6, sizeof(ipv6));
    });
    Check(WaitUntil([&] { return online() == 1; }), "the new session is online");
    Check(WaitUntil([&] {
              auto rows = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.ListByUser(ownerId, aliceId, 10, cb); });
              for (const SessionRecord &row : rows.value)
                  if (row.acctSessionId == "s2")
                      return row.framedIp == "2001:db8::2";
              return false;
          }),
          "Framed-IPv6-Address is the address of the session");
    r = Acct(h, 2, "alice", "s1", 120, 350);
    Check(WaitUntil([&] { return remaining() == 650; }), "the Stop of the killed session still charges its last bytes");
    Check(WaitUntil([&] {
              auto rows = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.ListByUser(ownerId, aliceId, 10, cb); });
              for (const SessionRecord &row : rows.value) {
                  if (row.acctSessionId == "s1")
                      return !row.active && row.terminateCause == "Shared-Users-Replaced" && row.downloadBytes == 350;
              }
              return false;
          }),
          "its row is closed with our reason");

    // ---- quota
    r = Acct(h, 3, "alice", "s2", 0, 700);
    Check(WaitUntil([&] { return remaining() == 0; }), "the download left is 0");
    h.Run([&] { service->Monitor().Tick(); });
    Check(WaitUntil([&] { return h.DisconnectCount() == 2; }) && h.Disconnect(1) == "alice/s2",
          "the monitor disconnects a session whose download is used up");
    r = Access(h, "alice", "pw1");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "No active profile", "login is refused once the download is used up (the profile is expired)");
    r = Acct(h, 2, "alice", "s2", 0, 710);
    Check(WaitUntil([&] { return online() == 0; }), "nothing is online at the end");

    // ---- restore after a restart
    r = Acct(h, 1, "alice", "s3", 0, 0);
    Check(WaitUntil([&] { return online() == 1; }), "a session is online before the restart");
    Check(WaitUntil([&] {
        auto rows = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.ListByUser(ownerId, aliceId, 10, cb); });
        return rows.ok && !rows.value.empty() && rows.value[0].acctSessionId == "s3" && rows.value[0].id > 0;
    }), "its row is stored");
    h.Run([&] { service->Stop(); service.reset(); });
    h.Run([&] {
        service = std::make_unique<RadiusService>(&h.reactor, users, profiles, userProfiles, sessions, routers, settings);
        started = service->Start(error);
    });
    Check(started && WaitUntil([&] { return online() == 1; }), "the active session is restored from the database");

    // ---- removing the active profile of an online user
    User dave = alice;
    dave.username = "dave";
    const int64_t daveId = Await<int64_t>([&](auto cb) { users.Create(dave, cb); }).value;
    Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerId, daveId, profileId, cb); });
    Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerId, daveId, profileId, cb); });
    r = Access(h, "dave", "pw1");
    Check(r.ok && r.type == ACCESS_ACCEPT, "dave (two profiles) can log in");
    r = Acct(h, 1, "dave", "d1", 0, 0);
    Check(WaitUntil([&] { return online() == 2; }), "dave is online");
    auto daveProfiles = [&] { return Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(daveId, cb); }).value; };
    int64_t activeId = 0;
    for (const UserProfile &up : daveProfiles())
        if (up.status == UserProfileStatus::Active)
            activeId = up.id;
    Check(activeId != 0, "dave has an active profile");
    const size_t disconnects = h.DisconnectCount();
    Await<int64_t>([&](auto cb) { userProfiles.Delete(activeId, cb); });
    h.Run([&] { service->ProfileRemovedAsync(daveId, activeId); });
    Check(WaitUntil([&] {
              for (const UserProfile &up : daveProfiles())
                  if (up.status == UserProfileStatus::Active)
                      return true;
              return false;
          }),
          "the next profile of dave became active");
    Check(online() == 2 && h.DisconnectCount() == disconnects, "his session goes on with the next profile (no disconnect)");
    activeId = daveProfiles().front().id;
    Await<int64_t>([&](auto cb) { userProfiles.Delete(activeId, cb); });
    h.Run([&] { service->ProfileRemovedAsync(daveId, activeId); });
    Check(WaitUntil([&] { return h.DisconnectCount() == disconnects + 1; }) && h.Disconnect(disconnects) == "dave/d1",
          "removing his last profile disconnects him");

    // ---- the router with address 0.0.0.0 serves every sender
    Router any = router;
    any.id = Await<std::optional<Router>>([&](auto cb) { routers.ListByOwner(ownerId, [cb](RepositoryResult<std::vector<Router>> &&l) {
        RepositoryResult<std::optional<Router>> one;
        one.value = l.value.front();
        cb(std::move(one));
    }); }).value->id;
    any.address = Router::AnyAddress;
    Check(Await<int64_t>([&](auto cb) { routers.Update(any, cb); }).ok, "router changed to 0.0.0.0");
    h.Run([&] { service->RoutersChanged(); });
    r = Access(h, "bob", "pw1");
    Check(r.ok && r.type == ACCESS_REJECT && r.message == "No active profile", "the 0.0.0.0 router answers a sender without its own router");
    any.address = "10.9.9.9";
    Await<int64_t>([&](auto cb) { routers.Update(any, cb); });
    h.Run([&] { service->RoutersChanged(); });
    r = Access(h, "bob", "pw1");
    Check(!r.ok, "after the address changed, the loopback sender is unknown again (dropped)");

    h.Run([&] { service.reset(); });
    db.Close();
    unlink(path);
    unlink((std::string(path) + "-wal").c_str());
    unlink((std::string(path) + "-shm").c_str());
}

int main()
{
    TestPolicy();
    TestSessionTable();
    TestService();
    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
