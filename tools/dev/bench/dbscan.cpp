// Device check (milestone 1): "Build game list" into a database gives what is in the device's game list. A full scan, then a scan of one system
// (the others are carried over). Writes only below the folder named on the command line. Not part of the GUI or a release.
// With a system name as second argument: only times scans of that system, on a copy of the device's database put there as scan.db
// (and of its cache.db, so that no file is read again). The log lines of the scan go to the GUI's log.
#include <cstdio>
#include <sys/time.h>

#include "DbGameDatabase.h"
#include "db/Cache.h"
#include "LegacyGameLibrary.h"
#include "LibraryScan.h"

static double now() { timeval t; gettimeofday(&t, nullptr); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
static int bad = 0;
static void expect(bool ok, const std::string &what) { if (!ok && ++bad <= 40) std::printf("DIFFERENT %s\n", what.c_str()); }

static bool run(LibraryScan &scan, const char *what, const std::vector<std::string> &only) {
    const double t = now();
    scan.start({}, only);
    while (scan.running()) scan.step();
    std::printf("%s: %s, %zu systems, %zu games, %.0fs %s\n", what, scan.state() == LibraryScan::State::Done ? "done" : "FAILED",
                scan.systemsFound(), scan.gamesFound(), (now() - t) / 1000, scan.error().c_str());
    std::fflush(stdout);
    return scan.state() == LibraryScan::State::Done;
}

static void compare(const std::string &file, const std::string &work) {
    LegacyGameLibrary flat;
    LegacyGameLibrary stored(std::unique_ptr<GameDatabase>(new DbGameDatabase(file, work, false)));
    flat.load();
    stored.load();
    size_t games = 0, groupGames = 0;
    expect(flat.systems().size() == stored.systems().size(), "system count " + std::to_string(flat.systems().size()) + " / " + std::to_string(stored.systems().size()));
    for (const GameSystem &a : flat.systems()) {
        const GameSystem *b = nullptr;
        for (const GameSystem &s : stored.systems()) if (s.name == a.name && s.group == a.group) b = &s;
        if (!b) { expect(false, "missing system " + a.name); continue; }
        expect(a.core == b->core && a.dbKey == b->dbKey && a.discBased == b->discBased && a.romDirs == b->romDirs, "system " + a.name);
        const std::vector<std::string> x = flat.pathsOf(a), y = stored.pathsOf(*b);
        expect(x == y, "games of " + a.name + " " + std::to_string(x.size()) + " / " + std::to_string(y.size()));
        games += x.size();
    }
    for (const char *catalogue : {GameDatabase::kArcadeManufacturers, GameDatabase::kArcadeCategories}) {
        const auto a = flat.database().groupsFor(catalogue), b = stored.database().groupsFor(catalogue);
        expect(a.size() == b.size(), catalogue);
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
            expect(a[i].name == b[i].name && a[i].count == b[i].count, "group " + a[i].name);
            const auto x = flat.database().pathsFor(a[i].key);
            expect(x == stored.database().pathsFor(b[i].key), "games of group " + a[i].name);
            groupGames += x.size();
        }
    }
    std::printf("compared %zu systems, %zu games, %zu arcade group entries; differences so far: %d\n", flat.systems().size(), games, groupGames, bad);
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) return 2;
    const std::string file = std::string(argv[1]) + "/scan.db", work = "/tmp/dbscan-work";
    const auto database = [&] { return std::unique_ptr<GameDatabase>(new DbGameDatabase(file, work, false)); };
    if (argc == 3) {
        db::cache::setFile(std::string(argv[1]) + "/cache.db");
        LibraryScan scan(database());
        for (int i = 0; i < 2; ++i)
            if (!run(scan, "scan of one system", {argv[2]})) return 1;
        return 0;
    }
    {
        LibraryScan scan(database());
        if (!run(scan, "full scan", {})) return 1;
    }
    compare(file, work + "-read");
    {
        LibraryScan scan(database());
        if (!run(scan, "scan of one system", {"Atari2600"})) return 1;
    }
    compare(file, work + "-read");
    std::printf("differences: %d\n", bad);
    return bad ? 1 : 0;
}
