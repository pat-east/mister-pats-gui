// Device measurement (docs/DB-MEASUREMENTS.md, M1, power cut). `write` commits in a loop beside a reading process until the power goes (or
// its time is up) and prints each committed number; `check` says whether the file survived and holds only whole commits. Driven by
// tools/dev/powercut-test.sh. Touches only the file named on the command line. Not part of the GUI or a release.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "sqlite3.h"

#define ROWS 50     // per commit
#define KEPT 400    // commits kept, so the file stays small and its pages are used again

static void run(sqlite3 *db, const char *sql) {
    char *e = 0;
    if (sqlite3_exec(db, sql, 0, 0, &e) != SQLITE_OK) { printf("FAIL %s: %s\n", sql, e); exit(1); }
}
static long one(sqlite3 *db, const char *sql) {
    sqlite3_stmt *s;
    long v = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &s, 0) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
    else { printf("FAIL %s: %s\n", sql, sqlite3_errmsg(db)); exit(1); }
    sqlite3_finalize(s);
    return v;
}
static sqlite3 *openDb(const char *file) {
    sqlite3 *db;
    if (sqlite3_open(file, &db) != SQLITE_OK) { printf("FAIL open\n"); exit(1); }
    sqlite3_busy_timeout(db, 5000);
    run(db, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");   // as the GUI (db/Database.cpp)
    return db;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    setvbuf(stdout, 0, _IOLBF, 0);
    if (!strcmp(argv[1], "check")) {
        sqlite3 *db = openDb(argv[2]);
        sqlite3_stmt *s;
        if (sqlite3_prepare_v2(db, "PRAGMA integrity_check", -1, &s, 0) != SQLITE_OK || sqlite3_step(s) != SQLITE_ROW ||
            strcmp((const char *)sqlite3_column_text(s, 0), "ok")) {
            printf("FAIL integrity: %s\n", sqlite3_errmsg(db));
            return 1;
        }
        sqlite3_finalize(s);
        if (one(db, "SELECT count(*) FROM sqlite_master WHERE name='t'") == 0) { printf("ok last=0\n"); return 0; }
        long rows = one(db, "SELECT count(*) FROM t"), first = one(db, "SELECT coalesce(min(n),0) FROM t"), last = one(db, "SELECT coalesce(max(n),0) FROM t");
        if (rows && rows != (last - first + 1) * ROWS) { printf("FAIL half a commit: rows=%ld first=%ld last=%ld\n", rows, first, last); return 1; }
        printf("ok last=%ld\n", last);
        sqlite3_close(db);
        return 0;
    }

    sqlite3 *db = openDb(argv[2]);
    run(db, "CREATE TABLE IF NOT EXISTS t(n INTEGER, b TEXT); CREATE INDEX IF NOT EXISTS ix_t_n ON t(n)");
    long n = one(db, "SELECT coalesce(max(n),0) FROM t");
    sqlite3_close(db);   // a connection is not carried over a fork
    pid_t reader = fork();
    if (reader == 0) {
        sqlite3 *r = openDb(argv[2]);
        for (time_t until = time(0) + 300; time(0) < until && getppid() != 1; usleep(20000)) one(r, "SELECT count(*) FROM t");
        _exit(0);
    }
    db = openDb(argv[2]);
    sqlite3_stmt *insert, *old;
    sqlite3_prepare_v2(db, "INSERT INTO t(n,b) VALUES(?,'/media/usb0/games/SNES/Some Game Title (USA).sfc')", -1, &insert, 0);
    sqlite3_prepare_v2(db, "DELETE FROM t WHERE n <= ?", -1, &old, 0);
    for (time_t until = time(0) + 300; time(0) < until; usleep(20000)) {
        run(db, "BEGIN IMMEDIATE");
        ++n;
        for (int i = 0; i < ROWS; ++i) {
            sqlite3_bind_int64(insert, 1, n);
            if (sqlite3_step(insert) != SQLITE_DONE) { printf("FAIL insert: %s\n", sqlite3_errmsg(db)); return 1; }
            sqlite3_reset(insert);
        }
        sqlite3_bind_int64(old, 1, n - KEPT);
        sqlite3_step(old);
        sqlite3_reset(old);
        run(db, "COMMIT");
        printf("commit %ld\n", n);
    }
    kill(reader, SIGTERM);
    return 0;
}
