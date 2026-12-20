# MikroBase

High-performance, multi-owner RADIUS server for MikroTik routers, in the spirit of MikroTik User Manager
but with its own feature set. One panel and one database serve many owners (sellers), each with their own users.

Built on [netRector](https://github.com/crazyfull/netRector) (epoll networking),
[libEZRadius](https://github.com/crazyfull/libEZRadius) (RADIUS / CoA) and
[RizWEB](https://github.com/crazyfull/RizWEB) (web server and web API).
Everything, including the SQLite and PostgreSQL drivers, is linked **statically**: the result is one portable binary.

## Status

| Step | Content | State |
|---|---|---|
| 0 | Project skeleton, static build (SQLite + libpq + BoringSSL), tests | done |
| 1 | Database Abstraction Layer (SQLite / PostgreSQL), worker pool + queue | done |
| 2 | Schema, migrations, seed and repositories (owners, users, routers, profiles, ...) | done |
| 3 | RADIUS: Auth, Accounting, CoA / Disconnect, online session list | done |
| 4 | Web API on RizWEB, owner panel, user portal, start-up config file, `main` wiring | done (4a-g) |
| 5 | Feedback round: Vue UIs from folders, HTTPS settings, profile switching / "both" limit, router stats, ring, CLI recovery | done (5a-e) |

## Build

Requirements: Linux, g++ 13 (C++17), CMake 3.22+, Ninja, git, perl, bison, python3, `libsqlite3-dev` (only when `scripts/BuildSqlite.sh` is not used).

```sh
git clone --recurse-submodules --depth 1 https://github.com/crazyfull/MikroBase && cd MikroBase
scripts/BuildBoringSsl.sh          # once: libs/boringssl  (static libssl / libcrypto)
scripts/BuildPostgresClient.sh     # once: libs/postgres   (static libpq, no optional dependencies)
scripts/BuildSqlite.sh             # optional: libs/sqlite (own static SQLite, no dlopen); else the system libsqlite3.a is used
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
./build/mikrobase --version
```

Options: `-DMIKROBASE_STATIC=OFF` (dynamic executable).

### Notes on the static binary

* glibc warns about `getaddrinfo` and `getpwuid_r` in static executables (and about `dlopen` when the system SQLite is used instead of `libs/sqlite`). Use an IP address (or a Unix socket)
  for PostgreSQL instead of a host name; MikroBase's own network code uses netRector's resolver.
* libpq is built without SSL: the PostgreSQL connection is not encrypted (use localhost, a Unix socket or a trusted network / tunnel).

## Database layer (`src/Database`)

`Database` is the only class the rest of MikroBase uses. SQL is written once with `?` placeholders; the connection
class of the chosen `DatabaseType` (SQLite or PostgreSQL) adapts it. Every statement is queued and executed by an
always-ready worker, and the result goes to a callback.

* SQLite: WAL mode, 1 writer worker + several reader workers (`query_only`), prepared statements cached per connection.
* PostgreSQL: a pool of workers, automatic reconnect.
* `ExecuteAsync` / `ExecuteTransactionAsync` (callback on a worker thread) and the blocking `Execute` for startup code.
* Tests: `ctest` runs the SQLite tests; set `MIKROBASE_TEST_PG="host=127.0.0.1 port=5432 dbname=postgres user=postgres"` to run the same tests on PostgreSQL.

## Schema and repositories (`src/Schema`, `src/Models`, `src/Repositories`)

* `SchemaMigrator` applies the numbered migrations of `SchemaMigrations.cpp` (one SQL script for both databases; `{PK}` is replaced by the
  auto-increment key of the chosen database) and records them in `schema_migrations`. `DatabaseSeeder` creates the main owner
  `admin` / `admin` (flagged `default_password`, so the panel can suggest a new one) and the default settings (RADIUS ports 1812 / 1813 / 3799).
* Tables: `owners`, `users` (unique per owner), `routers` (unique address, `0.0.0.0` = any IP, CoA port and secret per router),
  `profiles` (validity, start rule, download / upload / rate limits), `user_profiles` (remaining download, upload and expiry),
  `sessions`, `settings`. There are no limitation, attribute, payment or user-group tables.
* Every repository method is asynchronous (callback on a database worker). Methods take the owner id, so an owner only reaches its own rows.
* `RouterRepository` keeps a `RouterCache`: the RADIUS server finds router, owner and secret by source IP without a query; the cache is
  refreshed after every change of the routers table.
* Owner passwords are hashed (PBKDF2-HMAC-SHA256, BoringSSL). User passwords are stored in clear text because CHAP and MS-CHAP need them.
* The database connection itself (SQLite path / PostgreSQL connection string) cannot live in the database: it belongs to the start-up configuration (next steps).

## RADIUS (`src/Radius`)

`RadiusService` runs one `EZRadiusServer` on the netRector reactor (everything RADIUS happens on that one thread; database
callbacks return to it with `Post()`).

* **Access-Request** (`AuthHandler`): router (and so the owner) is found by source IP in the `RouterCache`, the user inside that owner.
  PAP, CHAP, MS-CHAPv1 and MS-CHAPv2 (`PasswordVerifier`). `AccessPolicy` decides: user enabled, profile waiting (starts now when it
  starts with first-auth) / active / not expired, download and upload left. The answer carries `Acct-Interim-Interval`,
  `Session-Timeout` (time left), `Mikrotik-Rate-Limit` and the MS-CHAPv2 proof. A wrong user or password always gives the same
  "Authentication failed".
* **shared_users**: when the user is online with all its slots used and signs in again successfully, the new login is **accepted**
  and the **oldest** session is disconnected (User Manager would reject the new one).
* **Accounting** (`AccountingHandler`): Start / Interim / Stop keep the in-memory `SessionTable` and, with every Interim and Stop,
  store the bytes since the previous report in the `sessions` row and subtract them from the remaining download / upload of the user's
  profile (download = Acct-Output-Octets, upload = Acct-Input-Octets, gigawords included). A session that arrives with an Interim only
  (for example after a restart without a stored row) is created then.
* **Disconnect** (`DisconnectService`, `SessionTerminator`): Disconnect-Request to the router's CoA port with its CoA secret. A session that was
  disconnected leaves the online list at once; the router's Stop (or a 5 minute timeout) closes its row and its last bytes are still charged.
* **Expiry** (`ExpiryMonitor`, every 10 s): sessions whose validity is over or whose download / upload is used up are disconnected.
* After a restart the sessions still marked active are restored into the list (`SessionRepository::LoadActive`).
* Call `RadiusService::RoutersChanged()` after a change of the routers table, and `KillUser()` when the panel disables or deletes a user.

**Router address `0.0.0.0` (any IP):** serves every sender that has no router of its own (exact addresses win). It uses the default
RAS of libEZRadius (`EZRASList::SetDefaultRAS`). The real router address for Disconnect-Requests is taken from the accounting packets.

## Release builds

Actions -> *Build static binary and release* -> Run workflow (manual): builds the static binary for x86_64 and aarch64, runs the tests and, when a tag such as `v0.1.0` is given, publishes a GitHub release with both archives and checksums.

## Running, web API and UI (`src/App`, `src/Web`, `ui/`)

    ./mikrobase [--config mikrobase.conf] [--sites] [--reset-sites [owner]] [--reset-https]

First start creates `mikrobase.db` (SQLite) and the owner `admin` / `admin`; the panel asks you to change it.
`mikrobase.conf` (`key = value`, optional) holds what is needed before the database is open: `db.type`, `db.sqlite_path`,
`db.postgres`, `listen`, `web.https_enabled`, `web.https_port`, `web.force_https`, `tls.cert`, `tls.key`, `ui.admin_dir`,
`ui.user_dir`. Ports of RADIUS and the web servers are in the settings table (Settings page, main owner only; restart to apply).

* One web port (`web.port`, default 8080; only the main owner changes it, in Settings) serves the owner panels and the user portals of all owners.
  Defaults: owner panel at `/`, user portal at `/portal/` (customers also enter the name of their seller there).
* Every owner can give its owner panel and its user portal a **domain / sub-domain and a path** (page "My addresses",
  `GET/PUT /api/me/sites`; the main owner sets them for any owner under Owners). The `Host` header and the path tell which
  owner a request is for, so e.g. `panel.shop.com/manage` and `my.shop.com/` need no extra port, a customer needs no seller
  name, and a sign-in on one owner's address is not valid on another's (cookies are also limited to the path). Point the DNS
  record of the domain to the server.
  **Lost address?** `mikrobase --sites` prints the panel / portal address of every owner, `mikrobase --reset-sites [owner]`
  clears domain and path (panel at `/`, portal at `/portal` of the server address again). The panel at `/` of the server IP
  is reachable unless an owner took the default address.
* HTTPS (Settings -> Web & HTTPS, main owner): enable, port, **force HTTPS** (the plain port only redirects), and a self-signed
  certificate (made automatically) or your own (pasted PEM, stored below `tls/` next to the config with the key mode 0600, or
  paths of files). Applies after a restart. If HTTPS locks you out run `mikrobase --reset-https`.
* User portal: the customer signs in with username and password and sees time and download / upload left, sessions, and can change the password.
* Settings -> Database (main owner): switch between SQLite and PostgreSQL. The target is opened, must be empty, all tables are copied with their ids, `mikrobase.conf` is rewritten and MikroBase restarts on the new database (RADIUS is paused meanwhile; the old database is left as a backup). Needs the start-up file to be writable.
* Disabling an owner removes its routers from RADIUS, disconnects its online users and ends every sign-in of it and of its users.
* Everything the UI does is a JSON API under `/api/...` (`{ok, data}` / `{ok:false, error}`), see the controllers in `src/Web`.
* The UIs are plain files, **not** compiled in: `ui/admin` (owner panel) and `ui/user` (user portal) sit in the `ui/` folder next to the
  binary (override with `ui.admin_dir` / `ui.user_dir`). They are two completely separate Vue 3 apps (no build step, own `res/`
  folder, runtime template compiler), so each can be restyled or replaced on its own. All URLs in them are relative, so they work
  under any domain / path prefix. The release archive contains the `ui/` folder.
* Users: the username is trimmed and lower-cased everywhere (create, login). A user has description, phone, email and Telegram id.
* Profiles: download, upload and "both" (total) volume in MB / GB, and separate upload / download speed. When the active
  profile ends (time or any volume) the next waiting profile starts at once, an online user is not disconnected (the speed of the new
  profile applies at the next login). "Renewal" removes all profiles of a user and gives a new one.
* Routers have counters like the MikroTik User Manager (authentication / accounting / rejected / broken requests) with reset.
* Sessions of a user are a ring: the newest N are kept (Settings -> Sessions, default 100).
* Login attempts are throttled; cookies are HttpOnly + SameSite=Strict. The CSP allows `'unsafe-eval'` (Vue compiles templates in the
  browser) and inline style attributes, but no inline script and no foreign origin.

## Statistics history (`src/Metrics`, `MetricsRepository`)

The dashboard draws graphs from two history tables (migration 7):

- **RADIUS** (`radius_stats`): bandwidth (download/upload) and requests (auth, accept, reject, accounting, bad) per member in periods of `stats.radius_interval` seconds (default 60, down to 1). The owner sees all members (or one), a member sees only the routers of its own. Kept `stats.radius_days` days (default 30).
- **Server** (`server_stats`, main owner only): CPU, memory and network of the whole server and of the MikroBase process, one sample every `stats.server_interval` seconds (default 5, down to 1; each point is the average of its interval, so a long step smooths short peaks), kept `stats.server_days` days (default 7). Read from `/proc` (Linux only). The network of the process is counted by netRector (`netrector::NetStats`: payload bytes of every socket, TLS counted as plain text).
- Both are settings (Settings > Statistics); older rows are deleted every hour. Counts and samples are collected in memory and written in one batch every 30 s (and at shutdown), so a short interval costs rows, not database writes per second; a crash loses at most 30 seconds. The dashboard has the tabs Overview, RADIUS traffic and Server; the interval changes apply at once (Settings > History).

## VPN app (`VpnRepository`, `VpnController`, `VpnClientController`)

Every member manages the VPN servers (host, port, country, TCP/TLS, SNI, binary-safe handshake header, UDP over TCP, min/max
tunnels), the DNS address and the notices (Markdown, "show N times per user") of its own VPN app in the panel menu **VPN**.
The app signs in with the username and password of an ordinary MikroBase user: `POST /api/client/v1/sync` authenticates and
returns settings, configs and notices in one answer (with an `etag`, so an unchanged refresh costs almost nothing) and
`POST /api/client/v1/notices/seen` counts displayed notices, `POST /api/client/v1/sessions` lists the connection history (paged) and
`POST /api/client/v1/password` changes the password. The app tells its platform / OS / app / core version in every request and the
dashboard tab **App requests** charts the requests per version (counted in memory, saved in batches). The seller is found by the **host name** of the request, so
two sellers can have the same username. A member can have **several domains** for the panel and the portal (table
`owner_sites`; `mikrobase --sites` lists them): when a domain changes, the old one keeps working.
Full contract for the app developer: [docs/VPN_APP_API.md](docs/VPN_APP_API.md).

## Cloud backups (`src/Cloud`)

The **Cloud** page of the panel backs up to Google Drive, in the folder `Mikrobase/<X>` (the root `Mikrobase` is fixed, `X` is a setting).

- **Backup file**: one SQLite file with the schema and the rows (`.mbk`), whatever database MikroBase runs on, so it can be restored into either. The `cloud.*` settings (Google secrets) are never put into it.
- **Who**: the main owner backs up everything or one panel; a member backs up its own panel only. Every owner sees the list of backups (a member: its own and the full ones) and can restore **its own part** (panel addresses and name, users, profiles, routers, sessions, traffic) from any of them. Only the main owner restores everything (MikroBase restarts afterwards) and deletes backups.
- **Safety**: before a restore the current data is saved to `<config folder>/cloud-work/safety-*.mbk` and put back if the restore fails. RADIUS is paused during a restore and the web API refuses changes.
- **Queue**: backups and restores go into one in-memory queue and a single worker runs them one by one (the queue is lost on restart; the history is not). The least gap between two backups, the automatic backup every N hours, the number of backups kept per kind (ring: newest N of the full ones, newest N of each panel) and the number of history lines are settings of the main owner (`cloud.*`, Cloud > Settings).
- **Google setup**: enable the Drive API and create an OAuth client of the type *TVs and Limited Input devices*, enter client id and secret in Cloud > Settings and press **Connect to Google** (OAuth device flow, scope `drive.file`: Google shows a short code to type; the refresh token is saved by itself). Set the consent screen to *In production*, otherwise Google ends the access after 7 days; when it ends, press Connect again. A token can still be pasted by hand. `MIKROBASE_GOOGLE_API` / `MIKROBASE_GOOGLE_TOKEN_URL` / `MIKROBASE_GOOGLE_DEVICE_URL` point to other endpoints (tests, gateways).
- **Recovery key**: the Google access data lives in the database, so it is not in the backups (and a new server could not reach Drive). Cloud > Settings > *Recovery key* downloads it as a JSON file (`GET /api/cloud/recovery`); on a new server load it in the same place (`POST /api/cloud/recovery`), then the backups are listed and can be restored. Keep the file safe: it holds the client secret and the token.
- Tests: `CloudTest` (archive, queue, rules, ring, history; on PostgreSQL too with `MIKROBASE_TEST_PG`) uses a folder as fake Drive.

## Code conventions

One class per file; files and classes in PascalCase, functions in CamelCase.
