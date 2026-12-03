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
| 2 | Schema and repositories (owners, users, routers, profiles, ...) | next |
| 3 | RADIUS: Auth, Accounting, CoA / Disconnect, session cache | |
| 4 | Web API on RizWEB and the panel UI | |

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

Options: `-DMIKROBASE_STATIC=OFF` (dynamic executable), `-DMIKROBASE_ENABLE_TLS=OFF` (no BoringSSL: no HTTPS and no MS-CHAP).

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

## Code conventions

One class per file; files and classes in PascalCase, functions in CamelCase.
