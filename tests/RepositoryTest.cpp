// Tests of the schema, the migrations, the seed and every repository, on SQLite and (when
// MIKROBASE_TEST_PG is set to a libpq connection string) on PostgreSQL. The PostgreSQL database
// must be a scratch database: its MikroBase tables are dropped first.
#include <cstdio>
#include <cstdlib>
#include <future>
#include <string>
#include <unistd.h>

#include "Core/BinaryText.h"
#include "Database/Database.h"
#include "Models/Profile.h"
#include "Repositories/MetricsRepository.h"
#include "Repositories/OwnerRepository.h"
#include "Repositories/ProfileRepository.h"
#include "Repositories/RouterRepository.h"
#include "Repositories/SessionRepository.h"
#include "Repositories/SettingsRepository.h"
#include "Repositories/UserProfileRepository.h"
#include "Repositories/UserRepository.h"
#include "Repositories/VpnRepository.h"
#include "Schema/DatabaseSeeder.h"
#include "Schema/SchemaMigrator.h"
#include "Schema/SettingKeys.h"
#include "Security/PasswordHasher.h"

using namespace mikrobase;

static int g_failures = 0;
static std::string g_label;

static void Check(bool condition, const std::string &what)
{
    std::printf("[%s] %s: %s\n", condition ? " ok " : "FAIL", g_label.c_str(), what.c_str());
    if (!condition)
        ++g_failures;
}

// Turns an asynchronous repository call into a blocking one for the tests.
template <typename T, typename Call>
static RepositoryResult<T> Await(Call call)
{
    auto promise = std::make_shared<std::promise<RepositoryResult<T>>>();
    std::future<RepositoryResult<T>> future = promise->get_future();
    call([promise](RepositoryResult<T> &&result) { promise->set_value(std::move(result)); });
    return future.get();
}

static void TestPasswordHasher()
{
    const std::string first = PasswordHasher::Hash("secret");
    const std::string second = PasswordHasher::Hash("secret");
    Check(!first.empty() && first != second, "hashes of the same password differ (random salt)");
    Check(PasswordHasher::Verify("secret", first) && PasswordHasher::Verify("secret", second), "right password verifies");
    Check(!PasswordHasher::Verify("Secret", first), "wrong password is refused");
    Check(!PasswordHasher::Verify("secret", "plain text") && !PasswordHasher::Verify("secret", ""), "garbage hash is refused");
}

static void TestSchema(Database &db)
{
    SchemaMigrator migrator(db);
    std::string error;
    const bool migrated = migrator.Migrate(error);
    Check(migrated, "migrate a new database: " + error);
    Check(migrator.CurrentVersion(error) == 11, "schema version is 11");
    Check(migrator.Migrate(error), "migrating again is harmless: " + error);
    Check(migrator.CurrentVersion(error) == 11, "schema version is still 11");

    DatabaseSeeder seeder(db);
    Check(seeder.Seed(error), "seed: " + error);
    Check(seeder.Seed(error), "seeding again is harmless: " + error);

    DatabaseResult owners = db.Execute(DatabaseStatement("SELECT COUNT(*) AS n FROM owners"));
    Check(owners.At(0, "n").AsInt64() == 1, "exactly one owner after seeding twice");

    SettingsRepository settings(db);
    auto all = Await<std::map<std::string, std::string>>([&](auto cb) { settings.GetAll(cb); });
    Check(all.ok && all.value[SettingKeys::AuthPort] == "1812" && all.value[SettingKeys::AcctPort] == "1813" &&
              all.value[SettingKeys::CoaPort] == "3799",
          "default RADIUS ports are stored");

    auto set = Await<int64_t>([&](auto cb) { settings.Set(SettingKeys::AuthPort, "11812", cb); });
    auto get = Await<std::optional<std::string>>([&](auto cb) { settings.Get(SettingKeys::AuthPort, cb); });
    Check(set.ok && get.ok && get.value && *get.value == "11812", "Set replaces a setting");
    auto missing = Await<std::optional<std::string>>([&](auto cb) { settings.Get("no.such.setting", cb); });
    Check(missing.ok && !missing.value, "unknown setting is empty");
}

static int64_t TestOwners(Database &db, int64_t &mainOwnerId)
{
    OwnerRepository owners(db);

    auto login = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("admin", "admin", cb); });
    Check(login.ok && login.value && login.value->isMain && login.value->defaultPassword, "admin / admin logs in as the main owner");
    mainOwnerId = login.value ? login.value->id : 0;
    Check(login.value && login.value->passwordHash.find("admin") == std::string::npos, "the password is stored hashed");

    auto bad = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("admin", "wrong", cb); });
    Check(bad.ok && !bad.value, "wrong password does not log in");

    auto created = Await<int64_t>([&](auto cb) { owners.Create("seller1", "pass1", "Seller One", cb); });
    Check(created.ok && created.value > 0, "create an owner: " + created.error);
    auto duplicate = Await<int64_t>([&](auto cb) { owners.Create("seller1", "other", "Again", cb); });
    Check(!duplicate.ok, "duplicate owner username is refused");

    auto sellerLogin = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("seller1", "pass1", cb); });
    Check(sellerLogin.ok && sellerLogin.value && !sellerLogin.value->isMain && !sellerLogin.value->defaultPassword, "new owner logs in, not main");

    auto changed = Await<int64_t>([&](auto cb) { owners.ChangePassword(mainOwnerId, "newpass", cb); });
    auto relogin = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("admin", "newpass", cb); });
    auto oldLogin = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("admin", "admin", cb); });
    Check(changed.ok && relogin.value && !relogin.value->defaultPassword && !oldLogin.value, "changing the password works and clears the default flag");

    auto disabled = Await<int64_t>([&](auto cb) { owners.Update(created.value, "Seller One", false, cb); });
    auto disabledLogin = Await<std::optional<Owner>>([&](auto cb) { owners.Authenticate("seller1", "pass1", cb); });
    Check(disabled.ok && !disabledLogin.value, "a disabled owner cannot log in");
    Await<int64_t>([&](auto cb) { owners.Update(created.value, "Seller One", true, cb); });   // the router tests need it enabled

    auto deleteMain = Await<int64_t>([&](auto cb) { owners.Delete(mainOwnerId, cb); });
    Check(deleteMain.ok && deleteMain.value == 0, "the main owner cannot be deleted");

    auto list = Await<std::vector<Owner>>([&](auto cb) { owners.List(cb); });
    Check(list.ok && list.value.size() == 2, "list shows both owners");
    return created.value;
}

static void TestRouters(Database &db, int64_t ownerA, int64_t ownerB)
{
    RouterRepository routers(db);

    Router first;
    first.ownerId = ownerA;
    first.name = "tower 1";
    first.address = "10.0.0.1";
    first.secret = "s1";
    first.coaPort = 3799;
    auto created = Await<int64_t>([&](auto cb) { routers.Create(first, cb); });
    Check(created.ok && created.value > 0, "create a router: " + created.error);
    Check(routers.Cache().Size() == 1, "the cache already holds the new router");
    {
        OwnerRepository ownerRepo(db);
        Await<int64_t>([&](auto cb) { ownerRepo.Update(ownerA, "Seller One", false, cb); });
        Await<int64_t>([&](auto cb) { routers.Reload(cb); });
        Check(routers.Cache().Size() == 0, "the routers of a disabled owner are not loaded");
        Await<int64_t>([&](auto cb) { ownerRepo.Update(ownerA, "Seller One", true, cb); });
        Await<int64_t>([&](auto cb) { routers.Reload(cb); });
        Check(routers.Cache().Size() == 1, "...and come back when the owner is enabled");
    }

    auto found = routers.Cache().Find("10.0.0.1");
    Check(found && found->ownerId == ownerA && found->secret == "s1" && found->EffectiveCoaSecret() == "s1", "cache finds the router by IP");
    Check(routers.Cache().Find("10.0.0.2") == nullptr, "an unknown IP has no router");

    Router any;
    any.ownerId = ownerB;
    any.name = "everything else";
    any.address = Router::AnyAddress;
    any.secret = "s-any";
    any.coaSecret = "coa-any";
    auto anyCreated = Await<int64_t>([&](auto cb) { routers.Create(any, cb); });
    Check(anyCreated.ok, "create a 0.0.0.0 router: " + anyCreated.error);
    auto viaAny = routers.Cache().Find("10.0.0.2");
    Check(viaAny && viaAny->ownerId == ownerB && viaAny->EffectiveCoaSecret() == "coa-any", "0.0.0.0 answers every unknown IP");
    auto exact = routers.Cache().Find("10.0.0.1");
    Check(exact && exact->ownerId == ownerA, "an exact IP wins over 0.0.0.0");

    auto duplicate = Await<int64_t>([&](auto cb) { routers.Create(first, cb); });
    Check(!duplicate.ok, "a second router with the same address is refused");

    Router changed = first;
    changed.id = created.value;
    changed.enable = false;
    auto updated = Await<int64_t>([&](auto cb) { routers.Update(changed, cb); });
    Check(updated.ok && updated.value == 1, "update a router");
    auto disabledFind = routers.Cache().Find("10.0.0.1");
    Check(disabledFind && disabledFind->ownerId == ownerB, "a disabled router leaves the cache (0.0.0.0 answers instead)");

    auto otherOwnerDelete = Await<int64_t>([&](auto cb) { routers.Delete(ownerB, created.value, cb); });
    Check(otherOwnerDelete.ok && otherOwnerDelete.value == 0, "an owner cannot delete the router of another owner");

    auto list = Await<std::vector<Router>>([&](auto cb) { routers.ListByOwner(ownerA, cb); });
    Check(list.ok && list.value.size() == 1 && !list.value[0].enable, "list by owner");

    auto reloaded = Await<int64_t>([&](auto cb) { routers.Reload(cb); });
    Check(reloaded.ok && reloaded.value == 1, "Reload() rebuilds the cache from the table (1 enabled router)");

    auto removed = Await<int64_t>([&](auto cb) { routers.Delete(ownerA, created.value, cb); });
    Check(removed.ok && removed.value == 1, "delete a router");
    auto removedAny = Await<int64_t>([&](auto cb) { routers.Delete(ownerB, anyCreated.value, cb); });
    Check(removedAny.ok && routers.Cache().Size() == 0, "cache is empty after deleting every router");
}

static void TestUsersProfilesAndSessions(Database &db, int64_t ownerA, int64_t ownerB)
{
    UserRepository users(db);
    ProfileRepository profiles(db);
    UserProfileRepository userProfiles(db);
    SessionRepository sessions(db);

    // --- users
    User ali;
    ali.ownerId = ownerA;
    ali.username = "ali";
    ali.password = "ali-pass";
    ali.sharedUsers = 2;
    auto aliId = Await<int64_t>([&](auto cb) { users.Create(ali, cb); });
    Check(aliId.ok && aliId.value > 0, "create a user: " + aliId.error);
    auto aliAgain = Await<int64_t>([&](auto cb) { users.Create(ali, cb); });
    Check(!aliAgain.ok, "the same username twice for one owner is refused");
    User aliOther = ali;
    aliOther.ownerId = ownerB;
    auto aliOtherId = Await<int64_t>([&](auto cb) { users.Create(aliOther, cb); });
    Check(aliOtherId.ok, "the same username for another owner is allowed");

    User invalid = ali;
    invalid.username = "bad";
    invalid.sharedUsers = 0;
    auto invalidResult = Await<int64_t>([&](auto cb) { users.Create(invalid, cb); });
    Check(!invalidResult.ok, "shared users below 1 is refused");

    auto found = Await<std::optional<User>>([&](auto cb) { users.FindByUsername(ownerA, "ali", cb); });
    Check(found.ok && found.value && found.value->password == "ali-pass" && found.value->sharedUsers == 2 && found.value->id == aliId.value,
          "find a user by owner and username");
    auto hidden = Await<std::optional<User>>([&](auto cb) { users.FindById(ownerB, aliId.value, cb); });
    Check(hidden.ok && !hidden.value, "an owner cannot see the user of another owner");

    User edited = *found.value;
    edited.password = "new-pass";
    edited.enable = false;
    auto edit = Await<int64_t>([&](auto cb) { users.Update(edited, cb); });
    auto editedFound = Await<std::optional<User>>([&](auto cb) { users.FindById(ownerA, aliId.value, cb); });
    Check(edit.ok && edit.value == 1 && editedFound.value && editedFound.value->password == "new-pass" && !editedFound.value->enable, "update a user");

    User reza = ali;
    reza.username = "reza";
    Await<int64_t>([&](auto cb) { users.Create(reza, cb); });
    auto count = Await<int64_t>([&](auto cb) { users.Count(ownerA, cb); });
    auto page = Await<std::vector<User>>([&](auto cb) { users.List(ownerA, 1, 1, cb); });
    Check(count.ok && count.value == 2 && page.ok && page.value.size() == 1 && page.value[0].username == "reza", "count and paged list");

    // --- profiles
    Profile monthly;
    monthly.ownerId = ownerA;
    monthly.name = "monthly 10GB";
    monthly.nameForUsers = "Monthly";
    monthly.validitySeconds = 30 * 24 * 3600;
    monthly.startWith = StartWith::FirstAuth;
    monthly.downloadLimit = 10000;
    monthly.uploadLimit = 0;
    monthly.rateLimit = "10M/20M";
    auto monthlyId = Await<int64_t>([&](auto cb) { profiles.Create(monthly, cb); });
    Check(monthlyId.ok && monthlyId.value > 0, "create a profile: " + monthlyId.error);

    Profile immediate = monthly;
    immediate.name = "daily";
    immediate.validitySeconds = 24 * 3600;
    immediate.startWith = StartWith::Assigned;
    immediate.downloadLimit = 0;
    auto immediateId = Await<int64_t>([&](auto cb) { profiles.Create(immediate, cb); });
    Check(immediateId.ok, "create a second profile");

    auto profileFound = Await<std::optional<Profile>>([&](auto cb) { profiles.FindById(ownerA, monthlyId.value, cb); });
    Check(profileFound.value && profileFound.value->rateLimit == "10M/20M" && profileFound.value->startWith == StartWith::FirstAuth &&
              profileFound.value->downloadLimit == 10000,
          "profile fields are stored (limits and rate limit live in the profile)");
    auto profileList = Await<std::vector<Profile>>([&](auto cb) { profiles.List(ownerA, cb); });
    Check(profileList.ok && profileList.value.size() == 2, "list profiles");

    // --- user profiles
    auto crossOwner = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerB, aliId.value, monthlyId.value, cb); });
    Check(!crossOwner.ok, "a profile cannot be assigned across owners");

    auto assigned = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, aliId.value, monthlyId.value, cb); });
    Check(assigned.ok && assigned.value > 0, "assign a first-auth profile: " + assigned.error);
    auto current = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.FindCurrent(aliId.value, static_cast<int64_t>(std::time(nullptr)), cb); });
    Check(current.value && current.value->status == UserProfileStatus::Waiting && current.value->downloadRemaining == 10000 &&
              current.value->uploadRemaining == UserProfile::Unlimited && current.value->expiresAt == 0,
          "it waits for the first authentication, with the limits as remaining amounts");

    auto started = Await<int64_t>([&](auto cb) { userProfiles.Start(assigned.value, monthly.validitySeconds, cb); });
    auto startedAgain = Await<int64_t>([&](auto cb) { userProfiles.Start(assigned.value, monthly.validitySeconds, cb); });
    auto running = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.FindCurrent(aliId.value, static_cast<int64_t>(std::time(nullptr)), cb); });
    Check(started.ok && started.value == 1 && startedAgain.value == 0 && running.value && running.value->status == UserProfileStatus::Active &&
              running.value->expiresAt > running.value->startedAt,
          "Start() activates it once and sets the expiry");
    Check(running.value && running.value->RemainingSeconds(running.value->startedAt) == monthly.validitySeconds &&
              running.value->RemainingSeconds(running.value->expiresAt + 5) == 0,
          "remaining time is computed from the expiry");

    Await<int64_t>([&](auto cb) { userProfiles.AddUsage(assigned.value, 4000, 123456, cb); });
    auto used = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.FindCurrent(aliId.value, static_cast<int64_t>(std::time(nullptr)), cb); });
    Check(used.value && used.value->downloadRemaining == 6000 && used.value->uploadRemaining == UserProfile::Unlimited,
          "usage lowers the remaining download, an unlimited upload stays unlimited");
    Await<int64_t>([&](auto cb) { userProfiles.AddUsage(assigned.value, 999999, 0, cb); });
    auto exhausted = Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(aliId.value, cb); });
    Check(exhausted.ok && exhausted.value.size() == 1 && exhausted.value[0].downloadRemaining == 0 &&
              exhausted.value[0].status == UserProfileStatus::Expired,
          "the remaining download never goes below 0 and an exhausted profile is expired");
    auto noneUsable = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.FindCurrent(aliId.value, static_cast<int64_t>(std::time(nullptr)), cb); });
    Check(noneUsable.ok && !noneUsable.value, "an exhausted profile is not usable any more");

    auto daily = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, aliId.value, immediateId.value, cb); });
    auto all = Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(aliId.value, cb); });
    Check(daily.ok && all.ok && all.value.size() == 2 && all.value[1].status == UserProfileStatus::Active &&
              all.value[1].downloadRemaining == UserProfile::Unlimited && all.value[1].expiresAt > 0,
          "an 'assigned' profile is active at once");

    auto expired = Await<int64_t>([&](auto cb) { userProfiles.ExpireFinished(running.value->expiresAt + 1, cb); });
    Check(expired.ok && expired.value == 1, "ExpireFinished() expires the active profiles whose validity is over");
    auto endedList = Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(aliId.value, cb); });
    Check(endedList.ok && endedList.value.size() == 2 && endedList.value[1].status == UserProfileStatus::Expired &&
              endedList.value[1].endedAt == endedList.value[1].expiresAt && endedList.value[0].endedAt > 0,
          "a profile that ran out of time records the moment it expired (its expiry time)");

    auto deleteUsedProfile = Await<int64_t>([&](auto cb) { profiles.Delete(ownerA, monthlyId.value, cb); });
    Check(!deleteUsedProfile.ok, "a profile that is given to a user cannot be deleted");

    // --- several profiles: an exhausted one hands over to the next waiting one
    {
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        User dora = ali;
        dora.username = "dora";
        auto doraId = Await<int64_t>([&](auto cb) { users.Create(dora, cb); });
        Profile both = monthly;
        both.name = "both 5000";
        both.downloadLimit = 0;
        both.totalLimit = 5000;
        auto bothId = Await<int64_t>([&](auto cb) { profiles.Create(both, cb); });
        Check(bothId.ok, "create a profile with a 'both' limit: " + bothId.error);
        auto first = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, doraId.value, bothId.value, cb); });
        auto second = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, doraId.value, monthlyId.value, cb); });
        auto started = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.ActivateNext(doraId.value, cb); });
        Check(started.value && started.value->id == first.value && started.value->status == UserProfileStatus::Active &&
                  started.value->totalRemaining == 5000,
              "ActivateNext starts the oldest waiting profile (with its 'both' limit)");
        auto waitingCount = Await<int64_t>([&](auto cb) { userProfiles.CountWaiting(doraId.value, first.value, cb); });
        Check(waitingCount.value == 1, "a reserve profile is counted");
        Await<int64_t>([&](auto cb) { userProfiles.AddUsage(first.value, 3000, 3000, cb); });
        auto detail = Await<std::vector<UserProfile>>([&](auto cb) { userProfiles.ListByUser(doraId.value, cb); });
        Check(detail.ok && detail.value.size() == 2 && detail.value[0].status == UserProfileStatus::Expired && detail.value[0].totalRemaining == 0,
              "download + upload past the 'both' limit expires the profile");
        auto usable = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.FindCurrent(doraId.value, now, cb); });
        Check(usable.value && usable.value->id == second.value, "the next profile is found although the first one is finished (login still works)");
        auto next = Await<std::optional<UserProfile>>([&](auto cb) { userProfiles.ActivateNext(doraId.value, cb); });
        Check(next.value && next.value->id == second.value && next.value->status == UserProfileStatus::Active, "ActivateNext switches to the reserve profile");
        auto removed = Await<int64_t>([&](auto cb) { userProfiles.DeleteAllForUser(doraId.value, cb); });
        Check(removed.ok && removed.value == 2, "DeleteAllForUser removes every profile (renewal)");
    }

    // --- sessions
    const int64_t routerId = [&] {
        RouterRepository routers(db);
        Router router;
        router.ownerId = ownerA;
        router.name = "r";
        router.address = "10.9.9.9";
        router.secret = "x";
        return Await<int64_t>([&](auto cb) { routers.Create(router, cb); }).value;
    }();

    SessionRecord session;
    session.ownerId = ownerA;
    session.userId = aliId.value;
    session.routerId = routerId;
    session.username = "ali";
    session.acctSessionId = "81000001";
    session.framedIp = "172.16.0.5";
    session.callingStationId = "AA:BB:CC:DD:EE:FF";
    auto sessionId = Await<int64_t>([&](auto cb) { sessions.Insert(session, cb); });
    Check(sessionId.ok && sessionId.value > 0, "insert a session: " + sessionId.error);

    auto interim = Await<int64_t>([&](auto cb) { sessions.UpdateAccounting(routerId, "81000001", 5000, 700, cb); });
    auto active = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.LoadActive(cb); });
    Check(interim.ok && interim.value == 1 && active.ok && active.value.size() == 1 && active.value[0].downloadBytes == 5000 &&
              active.value[0].uploadBytes == 700 && active.value[0].framedIp == "172.16.0.5",
          "interim update, and LoadActive returns the online session");

    auto closed = Await<int64_t>([&](auto cb) { sessions.Close(routerId, "81000001", 9000, 900, "User-Request", cb); });
    auto closedAgain = Await<int64_t>([&](auto cb) { sessions.Close(routerId, "81000001", 9000, 900, "User-Request", cb); });
    auto afterClose = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.LoadActive(cb); });
    Check(closed.ok && closed.value == 1 && closedAgain.value == 0 && afterClose.ok && afterClose.value.empty(), "Stop closes the session once");

    auto history = Await<std::vector<SessionRecord>>([&](auto cb) { sessions.ListByUser(ownerA, aliId.value, 10, cb); });
    Check(history.ok && history.value.size() == 1 && !history.value[0].active && history.value[0].terminateCause == "User-Request" &&
              history.value[0].downloadBytes == 9000,
          "the session history keeps the final totals");

    auto purged = Await<int64_t>([&](auto cb) { sessions.DeleteEndedBefore(history.value[0].endedAt + 1, cb); });
    Check(purged.ok && purged.value == 1, "old ended sessions can be deleted");

    // --- cascade: deleting a user removes its profiles and sessions
    Await<int64_t>([&](auto cb) { sessions.Insert(session, cb); });
    auto deleteUser = Await<int64_t>([&](auto cb) { users.Delete(ownerA, aliId.value, cb); });
    DatabaseResult leftovers = db.Execute(DatabaseStatement(
        "SELECT (SELECT COUNT(*) FROM user_profiles WHERE user_id = ?) + (SELECT COUNT(*) FROM sessions WHERE user_id = ?) AS n",
        {aliId.value, aliId.value}));
    Check(deleteUser.ok && deleteUser.value == 1 && leftovers.At(0, "n").AsInt64() == 0, "deleting a user deletes its user profiles and sessions");

    // --- clean-up of users whose profiles all expired long ago
    {
        User old;
        old.ownerId = ownerA;
        old.username = "cleanme";
        old.password = "x";
        const int64_t oldId = Await<int64_t>([&](auto cb) { users.Create(old, cb); }).value;
        User young = old;
        young.username = "keepme";
        const int64_t youngId = Await<int64_t>([&](auto cb) { users.Create(young, cb); }).value;
        User busy = old;
        busy.username = "busy";
        const int64_t busyId = Await<int64_t>([&](auto cb) { users.Create(busy, cb); }).value;
        auto oldUp = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, oldId, monthlyId.value, cb); });
        auto youngUp = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, youngId, monthlyId.value, cb); });
        auto busyUp1 = Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, busyId, monthlyId.value, cb); });
        Await<int64_t>([&](auto cb) { userProfiles.Assign(ownerA, busyId, monthlyId.value, cb); });
        const int64_t nowSeconds = static_cast<int64_t>(std::time(nullptr));
        for (int64_t upId : {oldUp.value, youngUp.value, busyUp1.value})
            Await<int64_t>([&](auto cb) { userProfiles.SetStatus(upId, UserProfileStatus::Expired, cb); });
        db.Execute(DatabaseStatement("UPDATE user_profiles SET ended_at = ? WHERE id IN (?, ?)", {nowSeconds - 40 * 86400, oldUp.value, busyUp1.value}));
        auto count = Await<int64_t>([&](auto cb) { users.CountExpiredUsers(ownerA, 30, cb); });
        Check(count.ok && count.value == 1, "clean-up counts only users whose profiles all expired 30+ days ago (not recent ones, not users with a waiting profile)");
        db.Execute(DatabaseStatement("UPDATE owners SET clean_days = 30 WHERE id = ?", {ownerA}));
        auto autoRemoved = Await<int64_t>([&](auto cb) { users.DeleteExpiredUsersAuto(cb); });
        auto gone = Await<std::optional<User>>([&](auto cb) { users.FindByUsername(ownerA, "cleanme", cb); });
        auto kept = Await<std::optional<User>>([&](auto cb) { users.FindByUsername(ownerA, "keepme", cb); });
        Check(autoRemoved.ok && autoRemoved.value == 1 && gone.ok && !gone.value && kept.value,
              "automatic clean-up deletes the old expired user and keeps the recent one");
        db.Execute(DatabaseStatement("UPDATE owners SET clean_days = 0 WHERE id = ?", {ownerA}));
        auto none = Await<int64_t>([&](auto cb) { users.DeleteExpiredUsersAuto(cb); });
        Check(none.ok && none.value == 0, "clean_days = 0 turns the automatic clean-up off");
        auto manual = Await<int64_t>([&](auto cb) { users.DeleteExpiredUsers(ownerA, 1, cb); });
        Check(manual.ok && manual.value == 0, "a user with a waiting profile or a recent expiry is never deleted");
    }

    // --- traffic per member: periods of 30 days, kept when users are deleted
    OwnerRepository owners(db);
    OwnerRepository::TrafficDeltas deltas;
    deltas[ownerA] = {100, 50};
    Check(Await<int64_t>([&](auto cb) { owners.FlushTraffic(deltas, cb); }).ok, "traffic flush");
    deltas[ownerA] = {10, 5};
    Await<int64_t>([&](auto cb) { owners.FlushTraffic(deltas, cb); });
    auto periods = Await<std::vector<TrafficPeriod>>([&](auto cb) { owners.ListTraffic(ownerA, cb); });
    Check(periods.ok && periods.value.size() == 1 && periods.value[0].downloadBytes == 110 && periods.value[0].uploadBytes == 55 &&
              periods.value[0].periodEnd - periods.value[0].periodStart == 30 * 86400,
          "traffic is added to the current 30-day period of the member");
    DatabaseResult none = db.Execute(DatabaseStatement("SELECT COUNT(*) AS n FROM member_traffic WHERE owner_id = ?", {ownerB}));
    Check(none.At(0, "n").AsInt64() == 1, "every member gets its first period (also without traffic)");
    db.Execute(DatabaseStatement("UPDATE member_traffic SET period_start = ?, period_end = ? WHERE owner_id = ?",
        {static_cast<int64_t>(std::time(nullptr)) - 30 * 86400 - 5, static_cast<int64_t>(std::time(nullptr)) - 5, ownerA}));
    Await<int64_t>([&](auto cb) { owners.FlushTraffic(OwnerRepository::TrafficDeltas{{ownerA, {7, 3}}}, cb); });
    periods = Await<std::vector<TrafficPeriod>>([&](auto cb) { owners.ListTraffic(ownerA, cb); });
    Check(periods.ok && periods.value.size() == 2 && periods.value[0].downloadBytes == 7 && periods.value[1].downloadBytes == 110,
          "after 30 days a new period starts from zero; the old one stays");
    auto delCurrent = Await<int64_t>([&](auto cb) { owners.DeleteTraffic(ownerA, periods.value[0].id, cb); });
    Check(delCurrent.ok && delCurrent.value == 0, "the current period cannot be deleted");
    auto delOld = Await<int64_t>([&](auto cb) { owners.DeleteTraffic(ownerA, periods.value[1].id, cb); });
    Check(delOld.ok && delOld.value == 1, "an old period can be deleted");
    Await<int64_t>([&](auto cb) { owners.ResetTraffic(ownerA, cb); });
    periods = Await<std::vector<TrafficPeriod>>([&](auto cb) { owners.ListTraffic(ownerA, cb); });
    Check(periods.ok && periods.value.size() == 1 && periods.value[0].downloadBytes == 0 && periods.value[0].uploadBytes == 0, "reset zeroes the current period");

    // --- cascade: deleting an owner removes everything it owns
    auto deleteOwner = Await<int64_t>([&](auto cb) { owners.Delete(ownerA, cb); });
    DatabaseResult rest = db.Execute(DatabaseStatement(
        "SELECT (SELECT COUNT(*) FROM users WHERE owner_id = ?) + (SELECT COUNT(*) FROM profiles WHERE owner_id = ?) + "
        "(SELECT COUNT(*) FROM routers WHERE owner_id = ?) AS n",
        {ownerA, ownerA, ownerA}));
    Check(deleteOwner.ok && deleteOwner.value == 1 && rest.At(0, "n").AsInt64() == 0, "deleting an owner deletes its users, profiles and routers: " + deleteOwner.error);
}

static void TestMetrics(Database &db, int64_t ownerA, int64_t ownerB)
{
    MetricsRepository metrics(db);
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    const int64_t b0 = now / 900 * 900 - 3600;     // aligned, so two buckets fall into one step of 900
    std::map<int64_t, RadiusCounts> c;
    c[ownerA].authRequests = 5; c[ownerA].downloadBytes = 100; c[ownerA].uploadBytes = 10;
    c[ownerB].authRequests = 2; c[ownerB].downloadBytes = 7;
    Check(Await<int64_t>([&](auto cb) { metrics.SaveRadius(b0, c, cb); }).ok, "radius history saved");
    Await<int64_t>([&](auto cb) { metrics.SaveRadius(b0, c, cb); });        // same bucket: counts add up
    Await<int64_t>([&](auto cb) { metrics.SaveRadius(b0 + 300, c, cb); });
    auto all = Await<std::vector<RadiusPoint>>([&](auto cb) { metrics.QueryRadius(0, b0, b0 + 600, 300, cb); });
    Check(all.ok && all.value.size() == 2 && all.value[0].counts.authRequests == 14 && all.value[0].counts.downloadBytes == 214 &&
              all.value[1].counts.authRequests == 7, "radius history of all members adds up per bucket: " + all.error);
    auto one = Await<std::vector<RadiusPoint>>([&](auto cb) { metrics.QueryRadius(ownerA, b0, b0 + 600, 900, cb); });
    Check(one.ok && one.value.size() == 1 && one.value[0].counts.authRequests == 15 && one.value[0].counts.uploadBytes == 30,
          "radius history of one member, grouped in a bigger step: " + one.error);

    ServerSample s;
    s.at = now - 120; s.seconds = 60; s.cpuPermille = 200; s.memUsed = 500; s.memTotal = 1000; s.netRx = 6000; s.netTx = 3000;
    s.procCpuPermille = 50; s.procRss = 40; s.procRx = 600; s.procTx = 300;
    Check(Await<int64_t>([&](auto cb) { metrics.SaveServer(s, cb); }).ok, "server sample saved");
    Check(Await<int64_t>([&](auto cb) { metrics.SaveServer(s, cb); }).ok, "the same sample twice is ignored");
    auto sp = Await<std::vector<ServerPoint>>([&](auto cb) { metrics.QueryServer(now - 600, now, 600, cb); });
    Check(sp.ok && sp.value.size() == 1 && sp.value[0].cpuPermille == 200 && sp.value[0].memUsed == 500 &&
              sp.value[0].netRxPerSecond == 100 && sp.value[0].procRxPerSecond == 10, "server history: averages and bytes per second: " + sp.error);

    ServerSample old = s; old.at = now - 10 * 86400;
    Await<int64_t>([&](auto cb) { metrics.SaveServer(old, cb); });
    Await<int64_t>([&](auto cb) { metrics.SaveRadius(now / 300 * 300 - 40 * 86400, c, cb); });
    Check(Await<int64_t>([&](auto cb) { metrics.Prune(30, 7, cb); }).ok, "prune");
    DatabaseResult left = db.Execute(DatabaseStatement("SELECT (SELECT COUNT(*) FROM server_stats) AS s, (SELECT COUNT(*) FROM radius_stats) AS r"));
    Check(left.At(0, "s").AsInt64() == 1 && left.At(0, "r").AsInt64() == 4, "prune removes only the history older than the retention");
}

static void TestBinaryText()
{
    g_label = "binary text";
    const std::string raw("GET / HTTP/1.1\r\n\x00\xff\x10", 21);
    std::string back;
    Check(BinaryText::FromBase64(BinaryText::ToBase64(raw), back) && back == raw, "base64 round trip keeps every byte");
    Check(!BinaryText::FromBase64("not base64!", back) && !BinaryText::FromBase64("QUJD=", back), "invalid base64 is refused");
    Check(BinaryText::FromHex(BinaryText::ToHex(raw), back) && back == raw && BinaryText::FromHex("47 45-54:0a", back) && back == "GET\n",
          "hex round trip, separators are ignored");
    std::string error;
    Check(BinaryText::Unescape(BinaryText::Escape(raw), back, error) && back == raw, "escaped text round trip: " + error);
    Check(BinaryText::Escape("abc") == "abc" && BinaryText::Escape("a\r\n") == "a\\r\\n", "plain text stays readable");
    Check(BinaryText::Unescape("A\\x42\\0", back, error) && back == std::string("AB\0", 3), "\\xHH and \\0 are understood");
    Check(!BinaryText::Unescape("\\xZZ", back, error), "a bad escape is refused");
}

static void TestOwnerSites(Database &db, int64_t ownerA, int64_t ownerB)
{
    g_label = "owner sites";
    OwnerRepository owners(db);
    std::vector<OwnerSite> list(3);
    list[0].kind = "panel"; list[0].host = "a.test"; list[0].path = "/manage";
    list[1].kind = "portal"; list[1].host = "a.test";
    list[2].kind = "portal"; list[2].host = "old-a.test";
    Check(Await<int64_t>([&](auto cb) { owners.ReplaceSites(ownerA, list, cb); }).value == 3, "several addresses of one owner are stored");
    auto all = Await<std::vector<OwnerSite>>([&](auto cb) { owners.ListSites(cb); });
    Check(all.ok && all.value.size() == 3 && all.value[0].ownerId == ownerA, "they are listed: " + all.error);
    std::vector<OwnerSite> clash(1);
    clash[0].kind = "portal"; clash[0].host = "a.test";
    auto taken = Await<int64_t>([&](auto cb) { owners.ReplaceSites(ownerB, clash, cb); });
    Check(!taken.ok, "an address of another owner is refused by the database");
    list.pop_back();
    Await<int64_t>([&](auto cb) { owners.ReplaceSites(ownerA, list, cb); });
    all = Await<std::vector<OwnerSite>>([&](auto cb) { owners.ListSites(cb); });
    Check(all.ok && all.value.size() == 2, "the list is replaced as a whole");
    Await<int64_t>([&](auto cb) { owners.ReplaceSites(ownerA, {}, cb); });
    all = Await<std::vector<OwnerSite>>([&](auto cb) { owners.ListSites(cb); });
    Check(all.ok && all.value.empty(), "an empty list means the default addresses");
}

static void TestVpn(Database &db, int64_t ownerA, int64_t ownerB)
{
    g_label = "vpn";
    VpnRepository vpn(db);
    UserRepository users(db);

    auto def = Await<VpnSettings>([&](auto cb) { vpn.GetSettings(ownerA, cb); });
    Check(def.ok && def.value.dns.empty() && def.value.refreshMinutes == 30 && def.value.reconnectDelaySeconds == 15, "defaults before anything is saved");
    VpnSettings st; st.ownerId = ownerA; st.dns = "1.1.1.1"; st.refreshMinutes = 15; st.reconnectDelaySeconds = 45; st.updatedAt = 100;
    Await<int64_t>([&](auto cb) { vpn.SaveSettings(st, cb); });
    st.dns = "9.9.9.9";
    Await<int64_t>([&](auto cb) { vpn.SaveSettings(st, cb); });
    auto got = Await<VpnSettings>([&](auto cb) { vpn.GetSettings(ownerA, cb); });
    Check(got.ok && got.value.dns == "9.9.9.9" && got.value.refreshMinutes == 15 && got.value.reconnectDelaySeconds == 45, "settings are saved and replaced");
    Check(Await<VpnSettings>([&](auto cb) { vpn.GetSettings(ownerB, cb); }).value.dns.empty(), "settings belong to one owner");

    VpnConfig c;
    c.ownerId = ownerA; c.name = "DE-1"; c.host = "de.example.com"; c.port = 443; c.country = "DE";
    c.protocol = "tls"; c.sni = "cdn.example.com"; c.header = std::string("\x16\x03\x01\x00\xff GET\r\n", 12);
    c.udpOverTcp = true; c.minTunnels = 2; c.maxTunnels = 8;
    auto id1 = Await<int64_t>([&](auto cb) { vpn.CreateConfig(c, cb); });
    c.name = "NL-1"; c.header.clear(); c.enable = false;
    auto id2 = Await<int64_t>([&](auto cb) { vpn.CreateConfig(c, cb); });
    Check(id1.ok && id2.ok && id2.value > id1.value, "configs are created: " + id1.error);
    auto f = Await<std::optional<VpnConfig>>([&](auto cb) { vpn.FindConfig(ownerA, id1.value, cb); });
    Check(f.ok && f.value && f.value->header.size() == 12 && f.value->header[4] == '\xff' && f.value->protocol == "tls" &&
              f.value->sni == "cdn.example.com" && f.value->udpOverTcp && f.value->maxTunnels == 8, "a binary header comes back byte for byte");
    Check(!Await<std::optional<VpnConfig>>([&](auto cb) { vpn.FindConfig(ownerB, id1.value, cb); }).value, "another owner cannot see it");
    auto enabled = Await<std::vector<VpnConfig>>([&](auto cb) { vpn.ListConfigs(ownerA, true, cb); });
    auto every = Await<std::vector<VpnConfig>>([&](auto cb) { vpn.ListConfigs(ownerA, false, cb); });
    Check(enabled.value.size() == 1 && every.value.size() == 2 && every.value[0].sortOrder < every.value[1].sortOrder, "enabled filter and order");
    Await<int64_t>([&](auto cb) { vpn.SetConfigOrder(ownerA, {id2.value, id1.value}, cb); });
    every = Await<std::vector<VpnConfig>>([&](auto cb) { vpn.ListConfigs(ownerA, false, cb); });
    Check(every.value.size() == 2 && every.value[0].id == id2.value, "the order can be changed");
    VpnConfig edited = *f.value; edited.name = "DE-2"; edited.header = "X";
    Await<int64_t>([&](auto cb) { vpn.UpdateConfig(edited, cb); });
    f = Await<std::optional<VpnConfig>>([&](auto cb) { vpn.FindConfig(ownerA, id1.value, cb); });
    Check(f.value && f.value->name == "DE-2" && f.value->header == "X", "a config is updated");
    Check(Await<int64_t>([&](auto cb) { vpn.DeleteConfig(ownerB, id1.value, cb); }).value == 0, "another owner cannot delete it");
    Check(Await<int64_t>([&](auto cb) { vpn.DeleteConfig(ownerA, id2.value, cb); }).value == 1, "the owner deletes it");

    // notices and the views of one user
    User u; u.ownerId = ownerA; u.username = "vpnuser"; u.password = "p";
    const int64_t userId = Await<int64_t>([&](auto cb) { users.Create(u, cb); }).value;
    VpnNotice n; n.ownerId = ownerA; n.title = "Hello"; n.body = "**hi**"; n.maxViews = 2;
    const int64_t nid = Await<int64_t>([&](auto cb) { vpn.CreateNotice(n, cb); }).value;
    VpnNotice forever = n; forever.title = "Always"; forever.maxViews = 0;
    Await<int64_t>([&](auto cb) { vpn.CreateNotice(forever, cb); });
    VpnNotice off = n; off.title = "Off"; off.enable = false;
    Await<int64_t>([&](auto cb) { vpn.CreateNotice(off, cb); });
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    auto shown = Await<std::vector<VpnNotice>>([&](auto cb) { vpn.ListNoticesFor(ownerA, userId, now, cb); });
    Check(shown.ok && shown.value.size() == 2, "a disabled notice is not shown: " + shown.error);
    Await<int64_t>([&](auto cb) { vpn.MarkNoticesSeen(ownerA, userId, {nid}, cb); });
    Await<int64_t>([&](auto cb) { vpn.MarkNoticesSeen(ownerA, userId, {nid}, cb); });
    shown = Await<std::vector<VpnNotice>>([&](auto cb) { vpn.ListNoticesFor(ownerA, userId, now, cb); });
    Check(shown.value.size() == 1 && shown.value[0].title == "Always", "after maxViews it is not shown again");
    Check(Await<int64_t>([&](auto cb) { vpn.MarkNoticesSeen(ownerB, userId, {nid}, cb); }).value == 0, "another owner cannot count views of this notice");
    auto viewers = Await<std::vector<std::pair<int64_t, int64_t>>>([&](auto cb) { vpn.CountNoticeViewers(ownerA, cb); });
    Check(viewers.ok && viewers.value.size() == 1 && viewers.value[0].first == nid && viewers.value[0].second == 1, "viewers are counted");
    VpnNotice again; again.id = nid; again.ownerId = ownerA; again.title = "Hello"; again.body = "changed"; again.maxViews = 2;
    Await<int64_t>([&](auto cb) { vpn.UpdateNotice(again, true, cb); });
    shown = Await<std::vector<VpnNotice>>([&](auto cb) { vpn.ListNoticesFor(ownerA, userId, now, cb); });
    Check(shown.value.size() == 2, "a changed notice is shown again (views reset)");
    VpnNotice later = again; later.startsAt = now + 3600;
    Await<int64_t>([&](auto cb) { vpn.UpdateNotice(later, false, cb); });
    shown = Await<std::vector<VpnNotice>>([&](auto cb) { vpn.ListNoticesFor(ownerA, userId, now, cb); });
    Check(shown.value.size() == 1, "a notice waits for its start time");
    Check(Await<int64_t>([&](auto cb) { vpn.DeleteNotice(ownerA, nid, cb); }).value == 1, "a notice is deleted");
    Await<int64_t>([&](auto cb) { vpn.DeleteNotice(ownerA, nid + 1, cb); });
    Await<int64_t>([&](auto cb) { vpn.DeleteNotice(ownerA, nid + 2, cb); });
    Check(Await<int64_t>([&](auto cb) { users.Delete(ownerA, userId, cb); }).ok, "the test user is removed again");
}

static void TestClientStats(Database &db, int64_t ownerA, int64_t ownerB)
{
    g_label = "client stats";
    // what a client may say about itself: cleaned and bounded
    JsonValue body = JsonValue::MakeObject();
    body.Set("platform", "  Android\n");
    body.Set("osVersion", std::string("Android 14 (API 34)\x01"));
    body.Set("appVersion", std::string(100, 'x'));
    body.Set("coreVersion", 5);
    ClientInfo cleaned = ClientStats::InfoFrom(body);
    Check(cleaned.platform == "android" && cleaned.osVersion == "Android 14 (API 34)" && cleaned.appVersion.size() == 48 &&
              cleaned.coreVersion.empty(), "client texts are cleaned and cut");

    ClientStats collector;
    ClientInfo a; a.platform = "android"; a.appVersion = "1.0"; a.coreVersion = "2.0";
    ClientInfo b = a; b.appVersion = "1.1";
    collector.Record(ownerA, 1000, a);
    collector.Record(ownerA, 1100, a);          // the same 5 minutes
    collector.Record(ownerA, 1100, b);
    collector.Record(ownerB, 1300, a);          // the next 5 minutes
    std::vector<ClientRow> taken = collector.Take();
    int64_t sum = 0;
    for (const ClientRow &row : taken)
        sum += row.requests;
    Check(taken.size() == 3 && sum == 4 && collector.Take().empty(), "requests are counted per owner, period and client; Take empties it");

    // saved in the database, added up, asked for per step
    MetricsRepository metrics(db);
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    const int64_t b0 = now / 3600 * 3600 - 7200;
    std::vector<ClientRow> rows(3);
    rows[0].bucket = b0;       rows[0].ownerId = ownerA; rows[0].info = a; rows[0].requests = 5;
    rows[1].bucket = b0 + 300; rows[1].ownerId = ownerA; rows[1].info = a; rows[1].requests = 3;
    rows[2].bucket = b0;       rows[2].ownerId = ownerB; rows[2].info = b; rows[2].requests = 2;
    Check(Await<int64_t>([&](auto cb) { metrics.SaveClientBatch(rows, cb); }).ok, "client history saved");
    Await<int64_t>([&](auto cb) { metrics.SaveClientBatch(rows, cb); });         // the same periods: the numbers add up
    auto all = Await<std::vector<ClientRow>>([&](auto cb) { metrics.QueryClients(0, b0, b0 + 600, 600, cb); });
    int64_t forA = 0, forB = 0;
    for (const ClientRow &row : all.value)
        (row.info.appVersion == "1.0" ? forA : forB) += row.requests;
    Check(all.ok && all.value.size() == 2 && forA == 16 && forB == 4, "all members: two clients, the periods of one step are summed: " + all.error);
    auto own = Await<std::vector<ClientRow>>([&](auto cb) { metrics.QueryClients(ownerB, b0, b0 + 600, 300, cb); });
    Check(own.ok && own.value.size() == 1 && own.value[0].info.appVersion == "1.1" && own.value[0].requests == 4, "one member sees only its own");
    Check(Await<int64_t>([&](auto cb) { metrics.Prune(1, 1, cb); }).ok, "old history is pruned");
}

static void RunAll(Database &db)
{
    TestSchema(db);
    int64_t mainOwnerId = 0;
    const int64_t sellerId = TestOwners(db, mainOwnerId);
    TestRouters(db, sellerId, mainOwnerId);
    TestMetrics(db, sellerId, mainOwnerId);        // before the users test: it deletes the seller
    TestClientStats(db, sellerId, mainOwnerId);
    TestBinaryText();
    TestOwnerSites(db, sellerId, mainOwnerId);
    TestVpn(db, sellerId, mainOwnerId);
    TestUsersProfilesAndSessions(db, sellerId, mainOwnerId);
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);     // a crash must not swallow the results printed so far
    g_label = "hash";
    TestPasswordHasher();

    {
        g_label = "sqlite";
        char path[] = "/tmp/mikrobase-repo-XXXXXX";
        int fd = mkstemp(path);
        if (fd >= 0)
            close(fd);

        DatabaseConfig config;
        config.sqlitePath = path;
        Database db;
        std::string error;
        const bool opened = db.Open(config, error);
        Check(opened, "open database: " + error);
        if (opened)
            RunAll(db);
        db.Close();
        unlink(path);
        unlink((std::string(path) + "-wal").c_str());
        unlink((std::string(path) + "-shm").c_str());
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
            db.Execute(DatabaseStatement::Script(
                "DROP TABLE IF EXISTS client_stats, vpn_notice_views, vpn_notices, vpn_configs, vpn_settings, owner_sites, server_stats, radius_stats, cloud_log, member_traffic, router_stats, sessions, user_profiles, profiles, routers, users, owners, settings, schema_migrations CASCADE"));
            RunAll(db);
            db.Execute(DatabaseStatement::Script(
                "DROP TABLE IF EXISTS client_stats, vpn_notice_views, vpn_notices, vpn_configs, vpn_settings, owner_sites, server_stats, radius_stats, cloud_log, member_traffic, router_stats, sessions, user_profiles, profiles, routers, users, owners, settings, schema_migrations CASCADE"));
        }
        db.Close();
    } else {
        std::printf("[skip] postgres tests (set MIKROBASE_TEST_PG to a libpq connection string)\n");
    }

    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
