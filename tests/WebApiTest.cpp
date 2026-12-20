// Tests of the web API: JSON, then both web servers (owner panel and user portal) on the loopback, driven through
// plain sockets with a cookie jar.
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <map>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

#include "Database/Database.h"
#include "Core/BinaryText.h"
#include "Json/JsonParser.h"
#include "Repositories/VpnRepository.h"
#include "Schema/DatabaseSeeder.h"
#include "Schema/SchemaMigrator.h"
#include "Web/UiFolder.h"
#include "Web/WebServices.h"

using namespace mikrobase;

static int g_failures = 0;

static void Check(bool condition, const std::string &what)
{
    std::printf("[%s] %s\n", condition ? " ok " : "FAIL", what.c_str());
    if (!condition)
        ++g_failures;
}

// ---------------------------------------------------------------- JSON

static void TestJson()
{
    JsonValue v;
    std::string error;
    Check(JsonParser::Parse("{\"a\":1,\"b\":[true,null,\"x\\u00e9\\n\"],\"c\":{\"d\":-2.5e1}}", v, error), "parses a document");
    Check(v.Get("a").AsInt() == 1 && v.Get("b").At(0).AsBool() && v.Get("b").At(1).IsNull() &&
              v.Get("b").At(2).AsString() == "x\xc3\xa9\n" && v.Get("c").Get("d").AsDouble() == -25.0,
          "values are read");
    Check(v.Get("missing").IsNull() && v.Get("a").AsString().empty(), "missing keys and wrong types are forgiving");

    JsonValue out = JsonValue::MakeObject();
    out.Set("t", "q\"\\\n\x01");
    out.Set("n", 5);
    out.Set("list", JsonValue::MakeArray()).Push(1);
    Check(out.Dump() == "{\"t\":\"q\\\"\\\\\\n\\u0001\",\"n\":5,\"list\":[1]}", "Dump escapes and keeps the order");

    for (const char *bad : {"", "{", "{\"a\":}", "[1,]", "01", "\"\\x\"", "{\"a\":1} x", "\"\\ud800\"", "nul", "{\"a\" 1}"}) {
        JsonValue ignored;
        Check(!JsonParser::Parse(bad, ignored, error), std::string("refuses: ") + bad);
    }
    std::string deep(40, '[');
    deep += std::string(40, ']');
    JsonValue ignored;
    Check(!JsonParser::Parse(deep, ignored, error), "refuses nesting over 32 levels");
}

// ---------------------------------------------------------------- HTTP client

struct Http
{
    int status = 0;
    JsonValue json;
    std::string raw;
    bool Ok() const { return json.Get("ok").AsBool(); }
};

struct Client
{
    uint16_t port;
    std::string cookieName;
    std::string cookie;
    std::string host = "localhost";
    std::string prefix;            // "/portal" for the default user portal

    Http Call(const std::string &method, const std::string &requestPath, const std::string &body = std::string(),
              const std::string &contentType = "application/json")
    {
        Http result;
        const std::string path = prefix + requestPath;
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
        if (connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
            close(fd);
            return result;
        }
        timeval timeout{5, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        std::string request = method + " " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n";
        if (!cookie.empty())
            request += "Cookie: " + cookieName + "=" + cookie + "\r\n";
        if (!body.empty())
            request += "Content-Type: " + contentType + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
        request += "\r\n" + body;
        send(fd, request.data(), request.size(), 0);

        char buffer[8192];
        ssize_t n;
        while ((n = recv(fd, buffer, sizeof(buffer), 0)) > 0)
            result.raw.append(buffer, static_cast<size_t>(n));
        close(fd);

        if (result.raw.size() > 12)
            result.status = std::atoi(result.raw.c_str() + 9);
        const size_t split = result.raw.find("\r\n\r\n");
        std::string head = split == std::string::npos ? result.raw : result.raw.substr(0, split);
        std::string payload = split == std::string::npos ? std::string() : result.raw.substr(split + 4);
        const std::string marker = "Set-Cookie: " + cookieName + "=";
        const size_t at = head.find(marker);
        if (at != std::string::npos) {
            const size_t start = at + marker.size();
            const size_t end = head.find_first_of(";\r", start);
            cookie = head.substr(start, end - start);
        }
        std::string error;
        JsonParser::Parse(payload, result.json, error);
        return result;
    }

    Http Get(const std::string &path) { return Call("GET", path); }
    Http Post(const std::string &path, const std::string &body = std::string()) { return Call("POST", path, body); }
    Http Put(const std::string &path, const std::string &body) { return Call("PUT", path, body); }
    Http Delete(const std::string &path) { return Call("DELETE", path); }
};

static const uint16_t kPanelPort = 48080;

static Client Portal(const std::string &cookie = std::string())
{
    return Client{kPanelPort, "mb_user", cookie, "localhost", "/portal"};
}

static void TestServices()
{
    char path[] = "/tmp/mikrobase-web-XXXXXX";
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
    Check(migrator.Migrate(error) && seeder.Seed(error), "database ready");

    OwnerRepository owners(db);
    UserRepository users(db);
    ProfileRepository profiles(db);
    UserProfileRepository userProfiles(db);
    SessionRepository sessions(db);
    RouterRepository routers(db);
    SettingsRepository settings(db);
    VpnRepository vpn(db);
    WebContext context(owners, users, profiles, userProfiles, sessions, routers, settings, nullptr);
    context.vpn = &vpn;

    WebApp::Options options;
    options.listenIp = "127.0.0.1";
    options.httpPort = kPanelPort;
    context.RefreshSites();
    WebServices services(context, options);
    services.SetPanelFolder(UiFolder(std::string(MIKROBASE_UI_DIR) + "/admin"));
    services.SetPortalFolder(UiFolder(std::string(MIKROBASE_UI_DIR) + "/user"));
    Check(services.Start(error), "web servers started: " + error);

    Client admin{kPanelPort, "mb_owner", ""};

    // ---- the embedded UI
    {
        Client anon{kPanelPort, "mb_owner", ""}, anonPortal = Portal();
        Http page = anon.Get("/");
        Check(page.status == 200 && page.raw.find("vue/main.js") != std::string::npos, "panel page is served");
        Check(anon.Get("/vue/main.js").status == 200 && anon.Get("/res/style.css").status == 200 && anon.Get("/res/vue.esm-browser.prod.js").status == 200, "panel scripts and styles are served");
        Check(anonPortal.Get("/").status == 200 && anonPortal.Get("/vue/main.js").status == 200, "portal page is served");
        Check(anon.Get("/nothing.js").status == 404, "unknown file: 404");
        auto refused = [&](const std::string &path) { const int status = anon.Get(path).status; return status == 400 || status == 404; };
        Check(refused("/../CMakeLists.txt") && refused("/res/../../CMakeLists.txt") && refused("/%2e%2e/CMakeLists.txt") && refused("/.git/config"),
              "the UI folder cannot be left (path traversal)");
    }

    // ---- owner sign-in
    Check(admin.Get("/api/me").status == 401, "no session: 401");
    Http r = admin.Post("/api/login", R"({"username":"admin","password":"nope"})");
    Check(r.status == 401 && !r.Ok(), "wrong password: 401");
    r = admin.Call("POST", "/api/login", "username=admin&password=admin", "application/x-www-form-urlencoded");
    Check(r.status == 415, "a body that is not JSON is refused (415)");
    r = admin.Post("/api/login", "{not json");
    Check(r.status == 400, "broken JSON: 400");
    r = admin.Post("/api/login", R"({"username":"admin","password":"admin"})");
    Check(r.status == 200 && r.Ok() && r.json.Get("data").Get("owner").Get("isMain").AsBool() &&
              r.json.Get("data").Get("owner").Get("defaultPassword").AsBool(),
          "admin/admin signs in and is told the password is the default");
    Check(r.json.Get("data").Get("owner").Get("passwordHash").IsNull(), "the hash is never sent");
    Check(r.raw.find("HttpOnly") != std::string::npos && r.raw.find("SameSite=Strict") != std::string::npos, "the cookie is HttpOnly and SameSite=Strict");
    Check(admin.Get("/api/me").Ok(), "the session works");

    r = admin.Post("/api/me/password", R"({"currentPassword":"bad","newPassword":"secret1"})");
    Check(r.status == 403, "password change needs the right current password");
    r = admin.Post("/api/me/password", R"({"currentPassword":"admin","newPassword":"abc"})");
    Check(r.status == 400, "a short new password is refused");
    r = admin.Post("/api/me/password", R"({"currentPassword":"admin","newPassword":"secret1"})");
    Check(r.status == 200, "password changed");
    Check(admin.Get("/api/me").json.Get("data").Get("owner").Get("defaultPassword").AsBool() == false, "the default-password flag is gone");
    Client other{kPanelPort, "mb_owner", ""};
    Check(other.Post("/api/login", R"({"username":"admin","password":"admin"})").status == 401, "the old password no longer works");
    Check(other.Post("/api/login", R"({"username":"admin","password":"secret1"})").status == 200, "the new one does");
    Check(other.Post("/api/me/password", R"({"currentPassword":"secret1","newPassword":"secret2"})").status == 200, "second sign-in changes it again");
    Check(admin.Get("/api/me").status == 401, "other sign-ins end after a password change");
    admin.cookie.clear();
    admin.Post("/api/login", R"({"username":"admin","password":"secret2"})");

    // ---- owners (main only)
    r = admin.Post("/api/owners", R"({"username":"seller2","password":"seller2pw","name":"Seller Two"})");
    Check(r.status == 201, "main owner creates an owner");
    Check(admin.Post("/api/owners", R"({"username":"seller2","password":"seller2pw"})").status == 409, "duplicate owner name: 409");
    const int64_t seller2Id = r.json.Get("data").Get("id").AsInt();
    Client seller{kPanelPort, "mb_owner", ""};
    Check(seller.Post("/api/login", R"({"username":"seller2","password":"seller2pw"})").status == 200, "the new owner signs in");
    Check(seller.Get("/api/owners").status == 403, "a normal owner cannot list owners");
    Check(seller.Post("/api/owners", R"({"username":"x","password":"123456"})").status == 403, "a normal owner cannot create owners");
    Check(seller.Delete("/api/owners/1").status == 403, "a normal owner cannot delete owners");
    Check(admin.Get("/api/owners").json.Get("data").Size() == 2, "the main owner sees both");
    Check(admin.Delete("/api/owners/1").status == 400, "nobody deletes itself");

    // ---- routers
    r = admin.Post("/api/routers", R"({"name":"r1","address":"10.0.0.1","secret":"s3cret"})");
    Check(r.status == 201, "router created");
    const int64_t routerId = r.json.Get("data").Get("id").AsInt();
    Check(admin.Post("/api/routers", R"({"name":"r2","address":"10.0.0.1","secret":"x"})").status == 409, "same address twice: 409");
    Check(admin.Post("/api/routers", R"({"name":"r2","address":"not-an-ip","secret":"x"})").status == 400, "bad address: 400");
    Check(admin.Post("/api/routers", R"({"name":"r2","address":"10.0.0.2","secret":"x","coaPort":70000})").status == 400, "bad port: 400");
    r = admin.Post("/api/routers", R"({"name":"any","address":"0.0.0.0","secret":"x"})");
    Check(r.status == 201 && !r.json.Get("data").Get("warning").AsString().empty(), "0.0.0.0 router gives a warning");
    Check(admin.Get("/api/routers").json.Get("data").Size() == 2, "routers listed");
    Check(seller.Get("/api/routers").json.Get("data").Size() == 0, "another owner does not see them");
    Check(seller.Put("/api/routers/" + std::to_string(routerId), R"({"name":"hacked"})").status == 404, "another owner cannot change them");
    Check(admin.Put("/api/routers/" + std::to_string(routerId), R"({"name":"renamed","coaPort":4000})").status == 200, "router updated");
    Check(admin.Get("/api/routers").json.Get("data").At(0).Get("coaPort").AsInt() == 4000, "...and the change is stored");

    // ---- profiles
    r = admin.Post("/api/profiles", R"({"name":"Gold","validitySeconds":2592000,"downloadLimit":1073741824,"rateLimit":"5M/10M","startWith":"first-auth"})");
    Check(r.status == 201, "profile created");
    const int64_t profileId = r.json.Get("data").Get("id").AsInt();
    Check(admin.Post("/api/profiles", R"({"name":"Bad","startWith":"never"})").status == 400, "bad startWith: 400");
    Check(admin.Post("/api/profiles", R"({"name":"Neg","downloadLimit":-5})").status == 400, "negative limit: 400");
    Check(admin.Put("/api/profiles/" + std::to_string(profileId), R"({"uploadLimit":500})").status == 200, "profile updated");
    Check(admin.Get("/api/profiles").json.Get("data").At(0).Get("uploadLimit").AsInt() == 500, "...and stored");
    Check(seller.Delete("/api/profiles/" + std::to_string(profileId)).status == 404, "another owner cannot delete it");

    // ---- users
    r = admin.Post("/api/users", R"({"username":"alice","password":"pw1234","sharedUsers":2,"comment":"vip","profileId":)" + std::to_string(profileId) + "}");
    Check(r.status == 201, "user created with a profile");
    const int64_t aliceId = r.json.Get("data").Get("id").AsInt();
    Check(admin.Post("/api/users", R"({"username":"alice","password":"x"})").status == 409, "duplicate user: 409");
    Check(admin.Post("/api/users", R"({"username":"bad","password":"x","profileId":9999})").status == 404, "a missing profile fails (404)");
    Check(admin.Get("/api/users?search=bad").json.Get("data").Get("total").AsInt() == 0, "...and leaves no half-made user");
    admin.Post("/api/users", R"({"username":"bob","password":"pw"})");
    r = admin.Get("/api/users");
    Check(r.json.Get("data").Get("total").AsInt() == 2 && r.json.Get("data").Get("items").Size() == 2, "users listed with a total");
    // user names are stored trimmed and in lower case; the new contact fields are kept
    r = admin.Post("/api/users", R"({"username":"  Carol ","password":"pw","description":"d","phone":"0912","email":"c@x.y","telegram":"carol"})");
    Check(r.status == 201, "a user name with spaces and capitals is accepted");
    const int64_t carolId = r.json.Get("data").Get("id").AsInt();
    r = admin.Get("/api/users/" + std::to_string(carolId));
    Check(r.json.Get("data").Get("username").AsString() == "carol" && r.json.Get("data").Get("phone").AsString() == "0912" &&
              r.json.Get("data").Get("telegram").AsString() == "carol" && r.json.Get("data").Get("description").AsString() == "d",
          "the user name is trimmed + lower case; description/phone/email/telegram are stored");
    Check(admin.Post("/api/users", R"({"username":"CAROL ","password":"x"})").status == 409, "the same name in another case is a duplicate");
    // renewal: every profile goes, the new one is given
    r = admin.Post("/api/users/" + std::to_string(carolId) + "/profiles", R"({"profileId":)" + std::to_string(profileId) + "}");
    Check(r.status == 201 || r.status == 200, "a profile is added to carol");
    r = admin.Post("/api/users/" + std::to_string(carolId) + "/renew", R"({"profileId":)" + std::to_string(profileId) + "}");
    Check(r.status == 200 || r.status == 201, "renewal works");
    r = admin.Get("/api/users/" + std::to_string(carolId));
    Check(r.json.Get("data").Get("profiles").Size() == 1, "renewal leaves exactly one (the new) profile");
    Check(admin.Post("/api/users/" + std::to_string(carolId) + "/renew", R"({"profileId":9999})").status == 404, "renewal with a missing profile: 404 and nothing is removed");
    r = admin.Get("/api/users/" + std::to_string(carolId));
    Check(r.json.Get("data").Get("profiles").Size() == 1, "...the old profile is still there");
    // the list carries profiles and the dashboard has the groups
    r = admin.Get("/api/users?search=carol");
    Check(r.json.Get("data").Get("items").At(0).Get("profiles").Size() == 1, "the user list holds the profiles of each user");
    r = admin.Get("/api/stats");
    Check(r.json.Get("data").Get("active").Get("count").AsInt() + r.json.Get("data").Get("unused").Get("count").AsInt() +
                  r.json.Get("data").Get("expired").Get("count").AsInt() + r.json.Get("data").Get("noProfile").Get("count").AsInt() ==
              r.json.Get("data").Get("users").AsInt(),
          "dashboard groups add up to the number of users");
    admin.Delete("/api/users/" + std::to_string(carolId));
    r = admin.Get("/api/users?search=ALI");
    Check(r.json.Get("data").Get("total").AsInt() == 1 && r.json.Get("data").Get("items").At(0).Get("username").AsString() == "alice", "search is case-insensitive");
    Check(admin.Get("/api/users?search=%25").json.Get("data").Get("total").AsInt() == 0, "a % in the search is literal");
    r = admin.Get("/api/users/" + std::to_string(aliceId));
    const JsonValue &up = r.json.Get("data").Get("profiles").At(0);
    Check(r.Ok() && up.Get("name").AsString() == "Gold" && up.Get("status").AsString() == "waiting" &&
              up.Get("remainingSeconds").AsInt() == 2592000 && up.Get("downloadRemaining").AsInt() == 1073741824,
          "user details show the profile with what is left");
    Check(seller.Get("/api/users/" + std::to_string(aliceId)).status == 404, "another owner cannot read the user");
    Check(seller.Put("/api/users/" + std::to_string(aliceId), R"({"enable":false})").status == 404, "...nor change it");
    Check(seller.Delete("/api/users/" + std::to_string(aliceId)).status == 404, "...nor delete it");
    Check(seller.Post("/api/users", R"({"username":"alice","password":"other"})").status == 201, "the same username is free for another owner");
    Check(admin.Put("/api/users/" + std::to_string(aliceId), R"({"sharedUsers":0})").status == 400, "sharedUsers 0 is refused");

    // ---- sessions and stats
    Check(admin.Get("/api/sessions/online").json.Get("data").Get("total").AsInt() == 0, "nobody online");
    Check(admin.Get("/api/sessions").Ok(), "session history answers");
    r = admin.Get("/api/stats");
    Check(r.json.Get("data").Get("users").AsInt() == 2 && r.json.Get("data").Get("routers").AsInt() == 2 &&
              r.json.Get("data").Get("profiles").AsInt() == 1,
          "stats count the owner's own things");

    // ---- settings
    Check(seller.Get("/api/settings").status == 403, "settings are for the main owner");
    r = admin.Get("/api/settings");
    Check(r.Ok() && r.json.Get("data").Get("radius.auth_port").AsString() == "1812", "default settings");
    Check(admin.Put("/api/settings", R"({"radius.auth_port":1645})").json.Get("data").Get("restartRequired").AsBool(), "a setting is stored");
    Check(admin.Get("/api/settings").json.Get("data").Get("radius.auth_port").AsString() == "1645", "...and read back");
    Check(admin.Put("/api/settings", R"({"radius.auth_port":70000})").status == 400, "port range checked");
    Check(admin.Put("/api/settings", R"({"evil":1})").status == 400, "unknown settings are refused");

    // ---- the user portal
    Client alice = Portal();
    Check(alice.Get("/api/me").status == 401, "portal: no session, 401");
    Check(alice.Post("/api/login", R"({"username":"alice","password":"wrong"})").status == 401, "portal: wrong password");
    // the same username at two sellers: the password finds one of them, or the customer names its seller
    admin.Post("/api/users", R"({"username":"carl","password":"same"})");
    seller.Post("/api/users", R"({"username":"carl","password":"same"})");
    Client carl = Portal();
    Check(carl.Post("/api/login", R"({"username":"carl","password":"same"})").status == 409, "portal: same name and password at two sellers asks for the seller");
    Check(carl.Post("/api/login", R"({"username":"carl","password":"same","seller":"nobody"})").status == 401, "portal: an unknown seller is refused");
    Check(carl.Post("/api/login", R"({"username":"carl","password":"same","seller":"seller2"})").status == 200, "portal: ...and the seller name settles it");
    Check(alice.Post("/api/login", R"({"username":"alice","password":"other"})").status == 200, "portal: the password alone finds the right 'alice' (seller2's)");
    alice.cookie.clear();
    r = alice.Post("/api/login", R"({"username":"alice","password":"pw1234"})");
    Check(r.status == 200 && r.Ok(), "portal: alice signs in");
    r = alice.Get("/api/me");
    Check(r.Ok() && r.json.Get("data").Get("username").AsString() == "alice" && !r.json.Get("data").Get("seller").AsString().empty(),
          "portal: account page");
    const JsonValue &mine = r.json.Get("data").Get("profiles").At(0);
    Check(mine.Get("name").AsString() == "Gold" && mine.Get("remainingSeconds").AsInt() == 2592000 &&
              mine.Get("downloadRemaining").AsInt() == 1073741824 && mine.Get("uploadLimit").AsInt() == 500,
          "portal: shows what is left of time and traffic");
    Check(r.json.Get("data").Get("comment").IsNull(), "portal: the owner's private comment is not shown");
    Check(alice.Get("/api/sessions").Ok(), "portal: sessions");
    Check(alice.Get("/api/users").status == 404 || alice.Get("/api/users").status == 405, "portal has no owner API");
    Client crossed{kPanelPort, "mb_owner", alice.cookie};
    Check(crossed.Get("/api/me").status == 401, "a portal session is useless on the owner panel");
    Client crossed2 = Portal(admin.cookie);
    Check(crossed2.Get("/api/me").status == 401, "an owner session is useless on the portal");

    Check(alice.Post("/api/password", R"({"currentPassword":"nope","newPassword":"newpw1"})").status == 403, "portal: wrong current password");
    Check(alice.Post("/api/password", R"({"currentPassword":"pw1234","newPassword":"abc"})").status == 400, "portal: short new password");
    Check(alice.Post("/api/password", R"({"currentPassword":"pw1234","newPassword":"newpw1"})").status == 200, "portal: password changed");
    Client alice2 = Portal();
    Check(alice2.Post("/api/login", R"({"username":"alice","password":"pw1234"})").status == 401, "portal: old password refused");
    Check(alice2.Post("/api/login", R"({"username":"alice","password":"newpw1"})").status == 200, "portal: new password works");
    r = admin.Get("/api/users/" + std::to_string(aliceId));
    Check(r.json.Get("data").Get("password").AsString() == "newpw1", "the owner sees the new password");

    // brute force protection
    Client guesser = Portal();
    int last = 0;
    for (int i = 0; i < 6; ++i)
        last = guesser.Post("/api/login", R"({"username":"bob","password":"guess)" + std::to_string(i) + "\"}").status;
    Check(last == 429, "portal: repeated wrong passwords are blocked (429)");
    Check(guesser.Post("/api/login", R"({"username":"bob","password":"pw"})").status == 429, "...even with the right one for a while");

    // ---- own domain / path of an owner (one port, the Host header and the path find the owner)
    r = seller.Put("/api/me/sites", R"({"panelHost":"shop.test:8080"})");
    Check(r.status == 400, "sites: a port in the domain is refused");
    r = seller.Put("/api/me/sites", R"({"panelPath":"/a b"})");
    Check(r.status == 400, "sites: a bad path is refused");
    Check(seller.Put("/api/me/sites", R"({"portalPath":"/portal"})").status == 409, "sites: the default portal address cannot be taken");
    r = seller.Put("/api/me/sites", R"({"panelHost":"Shop.Test","panelPath":"/manage/","portalHost":"shop.test"})");
    Check(r.status == 200, "sites: the owner sets its own addresses");
    r = seller.Get("/api/me/sites");
    Check(r.json.Get("data").Get("sites").Size() == 2 && r.json.Get("data").Get("sites").At(0).Get("host").AsString() == "shop.test" &&
              r.json.Get("data").Get("sites").At(0).Get("path").AsString() == "/manage" &&
              r.json.Get("data").Get("sites").At(0).Get("kind").AsString() == "panel", "sites: stored normalized");
    Check(admin.Put("/api/me/sites", R"({"panelHost":"shop.test","panelPath":"/manage"})").status == 409, "sites: an address of another owner is refused");
    Check(admin.Put("/api/owners/" + std::to_string(seller2Id) + "/sites", R"({"panelHost":"shop.test","panelPath":"/manage","portalHost":"shop.test"})").status == 200,
          "sites: the main owner can set them for an owner too");
    Check(seller.Put("/api/owners/1/sites", R"({})").status == 403, "sites: a normal owner cannot set those of others");

    Client shop{kPanelPort, "mb_owner", "", "shop.test", "/manage"};
    Check(shop.Post("/api/login", R"({"username":"admin","password":"secret2"})").status == 401, "sites: another owner cannot sign in on this address");
    Check(shop.Post("/api/login", R"({"username":"seller2","password":"seller2pw"})").status == 200, "sites: the owner signs in on its address");
    Check(shop.Get("/api/me").Ok(), "sites: the session works there");
    Client shopAdmin{kPanelPort, "mb_owner", admin.cookie, "shop.test", "/manage"};
    Check(shopAdmin.Get("/api/me").status == 401, "sites: a session of another owner is not valid there");
    Http page = shop.Get("/");
    Check(page.status == 200 && page.raw.find("vue/main.js") != std::string::npos, "sites: the panel page is served under its path");
    Client shopNoSlash{kPanelPort, "mb_owner", "", "shop.test", ""};
    Check(shopNoSlash.Get("/manage").status == 301, "sites: /manage redirects to /manage/");

    Client shopPortal{kPanelPort, "mb_user", "", "shop.test", ""};
    Check(shopPortal.Get("/").raw.find("vue/main.js") != std::string::npos, "sites: the portal page is served on the domain root");
    Check(shopPortal.Post("/api/login", R"({"username":"carl","password":"same"})").status == 200, "sites: no seller name needed, the address tells it");
    Check(shopPortal.Get("/api/me").json.Get("data").Get("username").AsString() == "carl", "sites: it is the user of that owner");
    admin.Post("/api/users", R"({"username":"dave","password":"davepw"})");
    Client shopDave{kPanelPort, "mb_user", "", "shop.test", ""};
    Check(shopDave.Post("/api/login", R"({"username":"dave","password":"davepw"})").status == 401, "sites: a user of another owner cannot sign in there");
    Client defaultDave = Portal();
    Check(defaultDave.Post("/api/login", R"({"username":"dave","password":"davepw"})").status == 200, "sites: the default portal still takes everybody");

    // ---- several domains per owner: a new domain is added, the old one keeps working
    r = admin.Put("/api/owners/" + std::to_string(seller2Id) + "/sites",
                  R"({"sites":[{"kind":"panel","host":"shop.test","path":"/manage"},{"kind":"portal","host":"shop.test"},)"
                  R"({"kind":"portal","host":"New-Shop.test"},{"kind":"panel","host":"new-shop.test","path":"/admin"}]})");
    Check(r.status == 200, "sites: an owner can have several domains");
    r = admin.Get("/api/owners/" + std::to_string(seller2Id) + "/sites");
    Check(r.json.Get("data").Get("sites").Size() == 4, "sites: all of them are listed");
    Client newPortal{kPanelPort, "mb_user", "", "new-shop.test", ""};
    Check(newPortal.Post("/api/login", R"({"username":"carl","password":"same"})").status == 200, "sites: the new domain signs in without a seller name");
    Check(shopPortal.Post("/api/login", R"({"username":"carl","password":"same"})").status == 200, "sites: the old domain still works");
    Check(admin.Put("/api/me/sites", R"({"sites":[{"kind":"portal","host":"new-shop.test"}]})").status == 409, "sites: a domain of another owner is refused");
    Check(admin.Put("/api/me/sites", R"({"sites":[{"kind":"portal","host":"a.test"},{"kind":"panel","host":"a.test"}]})").status == 409, "sites: the same address twice is refused");
    r = admin.Get("/api/owners");
    bool listed = false;
    for (size_t i = 0; i < r.json.Get("data").Size(); ++i)
        if (r.json.Get("data").At(i).Get("id").AsInt() == seller2Id)
            listed = r.json.Get("data").At(i).Get("sites").Size() == 4;
    Check(listed, "sites: the list of owners carries the addresses");

    // ---- the VPN app signs in by the domain: the same username of two sellers never mixes up
    Client appDefault{kPanelPort, "", "", "other.test", ""};
    Http sync = appDefault.Post("/api/client/v1/sync", R"({"username":"carl","password":"same"})");
    Check(sync.status == 409 && sync.json.Get("code").AsString() == "seller_required", "vpn: on a shared address the seller must be named");
    Client appNew{kPanelPort, "", "", "new-shop.test", ""};
    sync = appNew.Post("/api/client/v1/sync", R"({"username":"carl","password":"same"})");
    Check(sync.status == 200, "vpn: the domain of the seller settles the account");
    sync = appNew.Post("/api/client/v1/sync", R"({"username":"dave","password":"davepw"})");
    Check(sync.status == 401 && sync.json.Get("code").AsString() == "invalid_credentials", "vpn: a user of another seller is refused on this domain");

    // ---- a VPN server: one protocol, [crlf] / [host] in the header are replaced for the app, the panel keeps the text
    r = shop.Post("/api/vpn/configs", R"({"name":"X","host":"x.test","port":443,"protocol":"udp"})");
    Check(r.status == 400, "vpn: the protocol is tcp or tls");
    r = shop.Post("/api/vpn/configs", R"({"name":"X","host":"x.test","port":443,"protocol":"tcp","sni":"cdn.x.test",)"
                                      R"("header":{"format":"text","value":"GET / HTTP/1.1[CRLF]Host: [host][crlf][crlf]"}})");
    Check(r.status == 201, "vpn: the server is created");
    sync = appNew.Post("/api/client/v1/sync", R"({"username":"carl","password":"same"})");
    std::string headerBytes;
    BinaryText::FromBase64(sync.json.Get("data").Get("configs").At(0).Get("header").AsString(), headerBytes);
    Check(headerBytes == "GET / HTTP/1.1\r\nHost: cdn.x.test\r\n\r\n", "vpn: the app gets the header with [crlf] and [host] replaced");
    r = shop.Get("/api/vpn");
    Check(r.json.Get("data").Get("configs").At(0).Get("headerText").AsString().find("[CRLF]") != std::string::npos, "vpn: the panel shows the header as it was typed");

    // ---- the connections of the user (paged, newest first) and the password, through the app API
    DatabaseResult carlRow = db.Execute(DatabaseStatement("SELECT id FROM users WHERE owner_id = ? AND username = 'carl'", {seller2Id}));
    const int64_t carlId = carlRow.Ok() ? carlRow.At(0, 0).AsInt64() : 0;
    for (int i = 0; i < 5; ++i)
        db.Execute(DatabaseStatement("INSERT INTO sessions(owner_id, user_id, router_id, username, acct_session_id, framed_ip, started_at, last_update, "
                                     "ended_at, download_bytes, upload_bytes, terminate_cause, active) VALUES(?, ?, ?, 'carl', ?, '10.1.1.1', ?, ?, ?, 100, 50, 'User-Request', ?)",
                                     {seller2Id, carlId, routerId, "acct" + std::to_string(i), int64_t(1000 + i * 100), int64_t(1050 + i * 100),
                                      i == 4 ? int64_t(0) : int64_t(1050 + i * 100), int64_t(i == 4 ? 1 : 0)}));
    page = appNew.Post("/api/client/v1/sessions", R"({"username":"carl","password":"same","limit":2})");
    Check(page.status == 200 && page.json.Get("data").Get("sessions").Size() == 2 &&
              page.json.Get("data").Get("sessions").At(0).Get("active").AsBool() &&
              page.json.Get("data").Get("sessions").At(0).Get("endedAt").AsInt() == 0, "sessions: the newest come first, an online one has no end");
    const int64_t next = page.json.Get("data").Get("nextBefore").AsInt();
    Check(next > 0, "sessions: another page follows");
    page = appNew.Post("/api/client/v1/sessions", R"({"username":"carl","password":"same","limit":10,"before":)" + std::to_string(next) + "}");
    Check(page.status == 200 && page.json.Get("data").Get("sessions").Size() == 3 && page.json.Get("data").Get("nextBefore").AsInt() == 0 &&
              page.json.Get("data").Get("sessions").At(0).Get("durationSeconds").AsInt() == 50, "sessions: the last page ends with nextBefore 0");
    sync = appNew.Post("/api/client/v1/sync", R"({"username":"carl","password":"same"})");
    Check(sync.json.Get("data").Get("account").Get("onlineSessions").AsInt() == 1, "sync: the number of online sessions");
    Check(appNew.Post("/api/client/v1/sessions", R"({"username":"carl","password":"wrong"})").status == 401, "sessions: the password is checked");

    Check(appNew.Post("/api/client/v1/password", R"({"username":"carl","password":"same","newPassword":"abc"})").json.Get("code").AsString() == "weak_password",
          "password: a short new password is refused");
    Check(appNew.Post("/api/client/v1/password", R"({"username":"carl","password":"nope","newPassword":"newpass1"})").status == 401, "password: the old one must be right");
    Check(appNew.Post("/api/client/v1/password", R"({"username":"carl","password":"same","newPassword":"newpass1"})").status == 200, "password: changed");
    Check(appNew.Post("/api/client/v1/sync", R"({"username":"carl","password":"same"})").status == 401, "password: the old one does not work any more");
    Check(appNew.Post("/api/client/v1/sync", R"({"username":"carl","password":"newpass1"})").status == 200, "password: the new one works");
    Check(shopPortal.Post("/api/login", R"({"username":"carl","password":"newpass1"})").status == 200, "password: the portal takes it too");
    appNew.Post("/api/client/v1/password", R"({"username":"carl","password":"newpass1","newPassword":"same"})");   // for the tests that follow

    // ---- a disabled owner: its routers leave RADIUS, nobody of it can sign in
    r = seller.Post("/api/routers", R"({"name":"sr","address":"10.9.9.9","secret":"s"})");
    Check(r.status == 201, "owner router created");
    auto cacheHas = [&](bool expected) {
        for (int i = 0; i < 100; ++i) {
            bool has = false;
            for (const auto &router : routers.Cache().All())
                has = has || router->address == "10.9.9.9";
            if (has == expected)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return false;
    };
    Check(cacheHas(true), "the router is known");
    Check(admin.Put("/api/owners/" + std::to_string(seller2Id), R"({"enable":false})").status == 200, "owner disabled");
    Check(cacheHas(false), "...its routers are gone from the router list");
    Check(seller.Get("/api/me").status == 401, "...its sign-in ended");
    Check(shopPortal.Get("/api/me").status == 401, "...and the sign-ins of its users");
    Client late{kPanelPort, "mb_user", "", "shop.test", ""};
    Check(late.Post("/api/login", R"({"username":"carl","password":"same"})").status == 401, "...its users cannot sign in");
    Check(admin.Put("/api/owners/" + std::to_string(seller2Id), R"({"enable":true})").status == 200, "owner enabled again");
    Check(cacheHas(true), "...its routers are back");
    seller.cookie.clear();
    seller.Post("/api/login", R"({"username":"seller2","password":"seller2pw"})");

    // ---- disable user, delete things
    Check(admin.Put("/api/users/" + std::to_string(aliceId), R"({"enable":false})").status == 200, "user disabled");
    Check(alice2.Get("/api/me").status == 401, "...its portal sign-in ends");
    Check(admin.Delete("/api/users/" + std::to_string(aliceId) + "/profiles/9999").status == 404, "taking away a profile it does not have: 404");
    Check(admin.Delete("/api/profiles/" + std::to_string(profileId)).status == 409, "a profile in use cannot be deleted");
    Check(admin.Delete("/api/users/" + std::to_string(aliceId)).status == 200, "user deleted");
    Check(admin.Delete("/api/profiles/" + std::to_string(profileId)).status == 200, "...then the profile can go");
    Check(admin.Delete("/api/routers/" + std::to_string(routerId)).status == 200, "router deleted");
    Check(admin.Delete("/api/owners/" + std::to_string(seller2Id)).status == 200, "owner deleted");
    Check(seller.Get("/api/me").status == 401, "...and its sign-in ends");

    Check(admin.Post("/api/logout").status == 200 && admin.Get("/api/me").status == 401, "logout ends the session");

    services.Stop();
    db.Close();
    unlink(path);
    unlink((std::string(path) + "-wal").c_str());
    unlink((std::string(path) + "-shm").c_str());
}

int main()
{
    TestJson();
    TestServices();
    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
