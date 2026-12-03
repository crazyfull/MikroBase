// Tests of the Database Abstraction Layer.
//   SQLite: always (temporary file, real worker pool).
//   PostgreSQL: only when MIKROBASE_TEST_PG is set to a libpq connection string, e.g.
//     MIKROBASE_TEST_PG="host=127.0.0.1 port=5432 dbname=postgres user=postgres" ./DatabaseTest
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include "Database/Database.h"
#include "Database/PostgresConnection.h"

using namespace mikrobase;

static int g_failures = 0;

static void Check(bool condition, const std::string &what)
{
    std::printf("[%s] %s\n", condition ? " ok " : "FAIL", what.c_str());
    if (!condition)
        ++g_failures;
}

// The same checks run against every database type: this is the point of the abstraction layer.
static void RunCommonTests(Database &db, const std::string &label)
{
    const std::string prefix = label + ": ";

    Check(db.Execute(DatabaseStatement("DROP TABLE IF EXISTS dal_items")).Ok(), prefix + "drop table");
    DatabaseResult created = db.Execute(DatabaseStatement::Script(
        "CREATE TABLE dal_items (id INTEGER PRIMARY KEY, name TEXT NOT NULL, price REAL, note TEXT);"));
    Check(created.Ok(), prefix + "create table with a script: " + created.Error());

    // parameters of every kind, NULL included
    DatabaseResult inserted = db.Execute(DatabaseStatement(
        "INSERT INTO dal_items(id, name, price, note) VALUES(?, ?, ?, ?)", {1, "router", 12.5, nullptr}));
    Check(inserted.Ok() && inserted.AffectedRows() == 1, prefix + "insert with parameters: " + inserted.Error());

    DatabaseResult selected = db.Execute(DatabaseStatement("SELECT id, name, price, note FROM dal_items WHERE id = ?", {1}));
    Check(selected.Ok() && selected.RowCount() == 1, prefix + "select one row");
    Check(selected.At(0, "id").AsInt64() == 1, prefix + "integer cell");
    Check(selected.At(0, "name").AsString() == "router", prefix + "text cell");
    Check(selected.At(0, "price").AsDouble() == 12.5, prefix + "real cell");
    Check(selected.At(0, "note").IsNull(), prefix + "NULL cell");
    Check(selected.At(0, "nothing").IsNull() && selected.ColumnIndex("nothing") == -1, prefix + "unknown column gives NULL");

    // a placeholder inside a string literal is not a parameter
    DatabaseResult literal = db.Execute(DatabaseStatement("SELECT 'what?' AS question, ? AS answer", {42}));
    Check(literal.Ok() && literal.At(0, "question").AsString() == "what?" && literal.At(0, "answer").AsInt64() == 42,
          prefix + "question mark in a literal is kept");

    // errors are reported, the worker survives
    DatabaseResult bad = db.Execute(DatabaseStatement("SELECT * FROM table_that_does_not_exist"));
    Check(!bad.Ok() && !bad.Error().empty(), prefix + "bad SQL reports an error");
    Check(db.Execute(DatabaseStatement("SELECT 1")).Ok(), prefix + "pool still works after an error");

    DatabaseResult duplicate = db.Execute(DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(1, 'again')"));
    Check(!duplicate.Ok(), prefix + "constraint violation reports an error");

    // transaction: all or nothing
    DatabaseResult rolledBack = db.ExecuteTransaction({
        DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(10, 'a')"),
        DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(11, 'b')"),
        DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(1, 'duplicate id')"),
    });
    Check(!rolledBack.Ok(), prefix + "failing transaction reports the error");
    DatabaseResult countAfterRollback = db.Execute(DatabaseStatement("SELECT COUNT(*) AS n FROM dal_items"));
    Check(countAfterRollback.At(0, "n").AsInt64() == 1, prefix + "failing transaction was rolled back");

    DatabaseResult committed = db.ExecuteTransaction({
        DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(10, 'a')"),
        DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(11, 'b')"),
    });
    Check(committed.Ok() && committed.AffectedRows() == 2, prefix + "transaction commits");

    // many concurrent submitters: every callback runs exactly once, every row is stored
    const int threads = 8;
    const int perThread = 200;
    std::atomic<int> callbacks{0};
    std::atomic<int> failures{0};
    std::vector<std::thread> submitters;
    for (int t = 0; t < threads; ++t) {
        submitters.emplace_back([&, t] {
            for (int i = 0; i < perThread; ++i) {
                const int id = 1000 + t * perThread + i;
                const bool queued = db.ExecuteAsync(
                    DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(?, ?)", {id, "bulk"}),
                    [&](DatabaseResult &&result) {
                        if (!result.Ok())
                            ++failures;
                        ++callbacks;
                    });
                if (!queued)
                    ++failures;
            }
        });
    }
    for (std::thread &thread : submitters)
        thread.join();
    while (callbacks.load() < threads * perThread && failures.load() == 0)
        usleep(1000);
    Check(callbacks.load() == threads * perThread && failures.load() == 0,
          prefix + "1600 concurrent inserts, one callback each");

    DatabaseResult total = db.Execute(DatabaseStatement("SELECT COUNT(*) AS n FROM dal_items WHERE name = ?", {"bulk"}));
    Check(total.At(0, "n").AsInt64() == threads * perThread, prefix + "all concurrent rows are stored");

    // a read right after the write callback sees the data (even on a different reader worker)
    std::atomic<bool> readOk{false};
    std::atomic<bool> readDone{false};
    db.ExecuteAsync(DatabaseStatement("INSERT INTO dal_items(id, name) VALUES(99999, 'visible')"), [&](DatabaseResult &&) {
        db.ExecuteAsync(DatabaseStatement("SELECT name FROM dal_items WHERE id = 99999"), [&](DatabaseResult &&result) {
            readOk = result.Ok() && result.RowCount() == 1 && result.At(0, 0).AsString() == "visible";
            readDone = true;
        });
    });
    for (int i = 0; i < 5000 && !readDone; ++i)
        usleep(1000);
    Check(readDone && readOk, prefix + "read after write sees the new row");

    db.Execute(DatabaseStatement("DROP TABLE IF EXISTS dal_items"));
}

static void TestSqlite()
{
    char path[] = "/tmp/mikrobase-dal-XXXXXX";
    int fd = mkstemp(path);
    if (fd >= 0)
        close(fd);

    DatabaseConfig config;
    config.type = DatabaseType::Sqlite;
    config.sqlitePath = path;

    Database db;
    std::string error;
    const bool opened = db.Open(config, error);
    Check(opened, "sqlite: open pool: " + error);
    if (db.IsOpen()) {
        RunCommonTests(db, "sqlite");

        // reader connections must refuse to write
        DatabaseResult wal = db.Execute(DatabaseStatement("PRAGMA journal_mode"));
        Check(wal.Ok() && wal.At(0, 0).AsString() == "wal", "sqlite: WAL journal mode is on");
        db.Close();
        Check(!db.ExecuteAsync(DatabaseStatement("SELECT 1"), nullptr), "sqlite: closed database refuses jobs");
    }

    unlink(path);
    unlink((std::string(path) + "-wal").c_str());
    unlink((std::string(path) + "-shm").c_str());
}

static void TestQueueLimitAndDrain()
{
    char path[] = "/tmp/mikrobase-dal-XXXXXX";
    int fd = mkstemp(path);
    if (fd >= 0)
        close(fd);

    DatabaseConfig config;
    config.sqlitePath = path;
    config.maxQueuedJobs = 3;

    Database db;
    std::string error;
    const bool opened = db.Open(config, error);
    Check(opened, "queue: open pool: " + error);

    // The only writer is held inside the callback of the first job, so the queue (3 places) fills up.
    std::atomic<bool> blocked{false};
    std::atomic<bool> release{false};
    std::atomic<int> finished{0};
    int accepted = 0;
    db.ExecuteAsync(DatabaseStatement::Script("CREATE TABLE q(x)"), [&](DatabaseResult &&) {
        blocked = true;
        while (!release)
            usleep(1000);
        ++finished;
    });
    ++accepted;
    while (!blocked)
        usleep(1000);

    for (int i = 0; i < 10; ++i) {
        // INSERT goes to the writer queue (a SELECT would use the readers)
        if (db.ExecuteAsync(DatabaseStatement("INSERT INTO q VALUES(?)", {i}), [&](DatabaseResult &&) { ++finished; }))
            ++accepted;
    }
    Check(accepted == 4, "queue: a full queue refuses new jobs (accepted " + std::to_string(accepted) + " of 11, expected 4)");

    release = true;
    db.Close(); // drains
    Check(finished.load() == accepted, "queue: Close() runs every accepted job before it returns");

    unlink(path);
    unlink((std::string(path) + "-wal").c_str());
    unlink((std::string(path) + "-shm").c_str());
}

static void TestPlaceholderConversion()
{
    Check(PostgresConnection::ConvertPlaceholders("a = ? AND b = ?") == "a = $1 AND b = $2", "placeholders: ? becomes $n");
    Check(PostgresConnection::ConvertPlaceholders("x = '?' AND y = ?") == "x = '?' AND y = $1", "placeholders: quoted ? is kept");
    Check(PostgresConnection::ConvertPlaceholders("\"a?b\" = ?") == "\"a?b\" = $1", "placeholders: quoted identifier is kept");
}

static void TestStatement()
{
    Check(DatabaseStatement("  select 1").IsReadOnly(), "statement: select is read-only");
    Check(!DatabaseStatement("INSERT INTO t VALUES(1)").IsReadOnly(), "statement: insert is not read-only");
    Check(!DatabaseStatement::Script("select 1").IsReadOnly(), "statement: a script is never read-only");

    DatabaseType type;
    Check(ParseDatabaseType("PostgreSQL", type) && type == DatabaseType::Postgres, "type: postgresql parses");
    Check(ParseDatabaseType("sqlite", type) && type == DatabaseType::Sqlite, "type: sqlite parses");
    Check(!ParseDatabaseType("mysql", type), "type: unknown name is rejected");
}

static void TestPostgres()
{
    const char *connection = std::getenv("MIKROBASE_TEST_PG");
    if (!connection || !*connection) {
        std::printf("[skip] postgres tests (set MIKROBASE_TEST_PG to a libpq connection string)\n");
        return;
    }

    DatabaseConfig config;
    config.type = DatabaseType::Postgres;
    config.postgresConnectionString = connection;

    Database db;
    std::string error;
    const bool opened = db.Open(config, error);
    Check(opened, "postgres: open pool: " + error);
    if (db.IsOpen()) {
        RunCommonTests(db, "postgres");
        db.Close();
    }

    DatabaseConfig wrong = config;
    wrong.postgresConnectionString = "host=127.0.0.1 port=1 connect_timeout=2 dbname=none";
    Database failing;
    const bool failedOpen = !failing.Open(wrong, error);
    Check(failedOpen && !error.empty(), "postgres: unreachable server makes Open() fail");
}

int main()
{
    TestStatement();
    TestPlaceholderConversion();
    TestSqlite();
    TestQueueLimitAndDrain();
    TestPostgres();
    std::printf("%s\n", g_failures == 0 ? "all checks passed" : "some checks FAILED");
    return g_failures == 0 ? 0 : 1;
}
