// Proves that both database drivers are linked and usable from the static binary:
//  - SQLite runs a real query on an in-memory database
//  - libpq reports its version and fails cleanly when no server is reachable
#include <cstdio>
#include <string>

#include <sqlite3.h>
#include <libpq-fe.h>

#include "Core/BuildInfo.h"

static int g_failures = 0;

static void Check(bool condition, const char *what)
{
    std::printf("[%s] %s\n", condition ? " ok " : "FAIL", what);
    if (!condition)
        ++g_failures;
}

static void TestSqlite()
{
    sqlite3 *db = nullptr;
    Check(sqlite3_open(":memory:", &db) == SQLITE_OK, "sqlite: open in-memory database");
    Check(sqlite3_exec(db, "CREATE TABLE t(id INTEGER PRIMARY KEY, name TEXT);"
                           "INSERT INTO t(name) VALUES('mikrobase');", nullptr, nullptr, nullptr) == SQLITE_OK,
          "sqlite: create table and insert");

    sqlite3_stmt *stmt = nullptr;
    Check(sqlite3_prepare_v2(db, "SELECT name FROM t WHERE id = 1", -1, &stmt, nullptr) == SQLITE_OK,
          "sqlite: prepare select");
    bool gotRow = sqlite3_step(stmt) == SQLITE_ROW;
    Check(gotRow && std::string(reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0))) == "mikrobase",
          "sqlite: read the row back");
    sqlite3_finalize(stmt);
    sqlite3_close(db);
}

static void TestPostgresClient()
{
    Check(PQlibVersion() >= 140000, "libpq: version is 14 or newer");

    // port 1 on the loopback address: nothing listens there, the connection must fail without crashing
    PGconn *conn = PQconnectdb("host=127.0.0.1 port=1 connect_timeout=2 dbname=none");
    Check(conn != nullptr && PQstatus(conn) == CONNECTION_BAD, "libpq: unreachable server reported as CONNECTION_BAD");
    PQfinish(conn);
}

int main()
{
    std::printf("%s\n", mikrobase::BuildInfo::Describe().c_str());
    TestSqlite();
    TestPostgresClient();
    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
