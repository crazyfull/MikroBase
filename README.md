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
| 4 | Web API on RizWEB, owner panel, user portal, start-up config file, `main` wiring | done (4a-e); database switch SQLite -> PostgreSQL from the panel: next |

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

## Running, web API and UI (`src/App`, `src/Web`, `ui/`)

    ./mikrobase [--config mikrobase.conf]

First start creates `mikrobase.db` (SQLite) and the owner `admin` / `admin`; the panel asks you to change it.
`mikrobase.conf` (`key = value`, optional) holds what is needed before the database is open: `db.type`, `db.sqlite_path`,
`db.postgres`, `listen`, `web.https_port`, `web.user_https_port`, `tls.cert`, `tls.key`. Ports of RADIUS and the web
servers are in the settings table (Settings page, main owner only; restart to apply).

* Owner panel: `http://host:8080/` (owners, routers, profiles, users, online users, settings). Cookie `mb_owner`.
* User portal: `http://host:8081/` on its own port: the customer signs in with username and password and sees time
  and download / upload left, sessions, and can change the password. Cookie `mb_user`.
* Everything the UI does is a JSON API under `/api/...` (`{ok, data}` / `{ok:false, error}`), see the controllers in `src/Web`.
* The UI in `ui/` is plain JavaScript, compiled into the executable by `scripts/EmbedAssets.py` (no files next to the binary).
* Login attempts are throttled; cookies are HttpOnly + SameSite=Strict; the CSP forbids inline script and style.

## Code conventions

One class per file; files and classes in PascalCase, functions in CamelCase.
