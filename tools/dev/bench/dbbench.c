// Device measurement (docs/DB-MEASUREMENTS.md, M1 without the power cut, and M2): two processes on one WAL database on the card, and what a commit
// costs. Writes only the file named on the command line. Not part of the GUI or a release.
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#include "sqlite3.h"

static double now(void) { struct timeval t; gettimeofday(&t, 0); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
static void run(sqlite3 *db, const char *sql) {
    char *e = 0;
    if (sqlite3_exec(db, sql, 0, 0, &e) != SQLITE_OK) { printf("FAIL %s: %s\n", sql, e); exit(1); }
}
static long one(sqlite3 *db, const char *sql) {
    sqlite3_stmt *s; long v = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &s, 0) == SQLITE_OK && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
    else printf("FAIL %s: %s\n", sql, sqlite3_errmsg(db));
    sqlite3_finalize(s);
    return v;
}
static sqlite3 *openDb(const char *file) {
    sqlite3 *db;
    if (sqlite3_open(file, &db) != SQLITE_OK) { printf("FAIL open\n"); exit(1); }
    sqlite3_busy_timeout(db, 5000);
    run(db, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;");
    return db;
}
static void insert(sqlite3 *db, int rows, int perCommit) {
    sqlite3_stmt *s;
    sqlite3_prepare_v2(db, "INSERT INTO t(a,b) VALUES(?,'/media/usb0/games/SNES/Some Game Title (USA).sfc')", -1, &s, 0);
    double start = now(), worst = 0;
    int commits = 0;
    for (int i = 0; i < rows;) {
        double c = now();
        run(db, "BEGIN IMMEDIATE");
        for (int j = 0; j < perCommit && i < rows; ++j, ++i) { sqlite3_bind_int(s, 1, i); sqlite3_step(s); sqlite3_reset(s); }
        run(db, "COMMIT");
        ++commits;
        if (now() - c > worst) worst = now() - c;
    }
    printf("insert rows=%d per_commit=%d total=%.0fms avg=%.1fms worst=%.1fms\n", rows, perCommit, now() - start, (now() - start) / commits, worst);
    sqlite3_finalize(s);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const char *file = argv[1];
    unlink(file);
    sqlite3 *db = openDb(file);
    printf("journal=");
    sqlite3_stmt *s; sqlite3_prepare_v2(db, "PRAGMA journal_mode", -1, &s, 0); sqlite3_step(s); printf("%s\n", sqlite3_column_text(s, 0)); sqlite3_finalize(s);
    run(db, "CREATE TABLE t(a INTEGER, b TEXT)");
    insert(db, 20, 1);
    insert(db, 500, 100);
    insert(db, 40000, 40000);
    insert(db, 2000, 500);
    sqlite3_close(db);
    fflush(stdout);

    // Two processes: the child writes 200 small commits, the parent reads meanwhile.
    pid_t child = fork();
    if (child == 0) {
        sqlite3 *w = openDb(file);
        run(w, "CREATE TABLE u(a INTEGER)");
        for (int i = 0; i < 200; ++i) run(w, "INSERT INTO u VALUES(1)");
        sqlite3_close(w);
        _exit(0);
    }
    sqlite3 *r = openDb(file);
    long reads = 0, seen = 0, changes = 0, last = -1;
    int status = 0;
    double start = now();
    while (waitpid(child, &status, WNOHANG) == 0 && now() - start < 60000) {
        if (one(r, "SELECT count(*) FROM sqlite_master WHERE name='u'") == 1) {
            seen = one(r, "SELECT count(*) FROM u");
            long version = one(r, "PRAGMA data_version");
            if (version != last) { ++changes; last = version; }
            ++reads;
        }
        usleep(2000);
    }
    printf("two_processes writer_exit=%d reads=%ld changes_seen=%ld last_seen=%ld final=%ld in %.0fms\n",
           WEXITSTATUS(status), reads, changes, seen, one(r, "SELECT count(*) FROM u"), now() - start);
    start = now();
    long n = one(r, "SELECT count(*) FROM t WHERE b LIKE '%Title%'");
    printf("scan rows=%ld %.0fms\n", n, now() - start);
    start = now();
    run(r, "PRAGMA integrity_check");
    run(r, "PRAGMA wal_checkpoint(TRUNCATE)");
    printf("check_and_checkpoint %.0fms\n", now() - start);
    sqlite3_close(r);
    return 0;
}
