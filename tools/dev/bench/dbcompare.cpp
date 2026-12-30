// Device check (milestone 1): the database gives the same library as the flat files, and how long it takes. Reads the device's game list and lists,
// writes only the database named on the command line. Not part of the GUI or a release.
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <sys/time.h>

#include "DbGameDatabase.h"
#include "DbImport.h"
#include "Favorites.h"
#include "History.h"
#include "LegacyGameLibrary.h"
#include "Playlists.h"
#include "Storage.h"

static double now() { timeval t; gettimeofday(&t, nullptr); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
static int bad = 0;
static void expect(bool ok, const std::string &what) { if (!ok) { ++bad; std::printf("DIFFERENT %s\n", what.c_str()); } }

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    double t = now();
    db::Database *d = db::open(argv[1]);
    if (!d) return 1;
    std::printf("open and migrate %.0fms, schema %d\n", now() - t, db::schemaVersion(*d));
    t = now();
    expect(dbimport::importGameList(*d, GameDatabase::kDirectory), "import");
    std::printf("import game list %.0fms\n", now() - t);
    t = now();
    expect(dbimport::importGameList(*d, GameDatabase::kDirectory), "import again");
    std::printf("import unchanged %.0fms\n", now() - t);

    t = now();
    LegacyGameLibrary flat;   // (built from GameDatabase directly: never the switch)
    flat.load();
    std::printf("load flat %.0fms\n", now() - t);
    t = now();
    LegacyGameLibrary stored(std::unique_ptr<GameDatabase>(new DbGameDatabase(argv[1], "/tmp/dbcompare-work", false)));
    stored.load();
    std::printf("load database %.0fms\n", now() - t);

    expect(flat.systems().size() == stored.systems().size(), "system count");
    size_t games = 0;
    double flatPaths = 0, dbPaths = 0;
    for (size_t i = 0; i < flat.systems().size() && i < stored.systems().size(); ++i) {
        const GameSystem &a = flat.systems()[i], &b = stored.systems()[i];
        expect(a.name == b.name && a.group == b.group && a.core == b.core && a.dbKey == b.dbKey && a.discBased == b.discBased, "system " + a.name);
        expect(a.romDirs == b.romDirs && a.mediaDirs == b.mediaDirs, "folders of " + a.name);
        t = now(); const std::vector<std::string> x = flat.pathsOf(a); flatPaths += now() - t;
        t = now(); const std::vector<std::string> y = stored.pathsOf(b); dbPaths += now() - t;
        expect(x == y, "games of " + a.name);
        games += x.size();
    }
    std::printf("compared %zu systems, %zu games; read lists: flat %.0fms, database %.0fms\n", flat.systems().size(), games, flatPaths, dbPaths);
    size_t groupGames = 0;
    for (const char *catalogue : {GameDatabase::kArcadeManufacturers, GameDatabase::kArcadeCategories}) {
        const auto a = flat.database().groupsFor(catalogue), b = stored.database().groupsFor(catalogue);
        expect(a.size() == b.size(), catalogue);
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
            expect(a[i].name == b[i].name && a[i].count == b[i].count && a[i].key == b[i].key, "group " + a[i].name);
            const auto x = flat.database().pathsFor(a[i].key);
            expect(x == stored.database().pathsFor(b[i].key), "games of group " + a[i].name);
            groupGames += x.size();
        }
    }
    std::printf("compared arcade groups, %zu entries\n", groupGames);

    // Only here are the user's lists read: from the flat files (the switch on the device may be on, so say so), then back from this database.
    Favorites favorites;
    History history;
    Playlists playlists;
    {
        storage::FlatFilesOnly flatOnly;
        favorites.load();
        history.load();
        playlists.load();
    }
    expect(favorites.storeIn(*d) && history.storeIn(*d) && playlists.storeIn(*d), "store lists");
    auto same = [](const std::vector<db::Entry> &a, const std::string &system, const std::string &path, const std::string &name, size_t i) {
        return i < a.size() && a[i].system == system && a[i].path == path && a[i].name == name;
    };
    const auto f = db::entries(*d, "favorites"), h = db::entries(*d, "recent");
    expect(f.size() == favorites.size(), "favorites count");
    for (size_t i = 0; i < favorites.size(); ++i) { const auto &e = favorites.entries()[i]; expect(same(f, e.system, e.path, e.name, i), "favorite " + e.name); }
    expect(h.size() == history.size(), "recently played count");
    for (size_t i = 0; i < history.size(); ++i) { const auto &e = history.entries()[i]; expect(same(h, e.system, e.path, e.name, i), "recent " + e.name); }
    expect(db::lists(*d, "playlist").size() == playlists.lists().size(), "playlist count");
    for (const Playlists::List &list : playlists.lists()) {
        const auto stored_ = db::entries(*d, list.id);
        expect(stored_.size() == list.entries.size(), "playlist " + list.name);
        for (size_t i = 0; i < list.entries.size(); ++i) { const auto &e = list.entries[i]; expect(same(stored_, e.system, e.path, e.name, i), "entry of " + list.name); }
    }
    std::printf("lists: %zu favorites, %zu recently played, %zu playlists\n", favorites.size(), history.size(), playlists.lists().size());

    t = now();
    for (int i = 0; i < 20; ++i) favorites.storeIn(*d);
    std::printf("write favorites unchanged %.0fms each\n", (now() - t) / 20);
    db::List changed{"favorites", "favorites", "", "", db::entries(*d, "favorites")};
    t = now();
    for (int i = 0; i < 20; ++i) {   // one favorite off and on again
        const db::Entry entry = changed.entries[changed.entries.size() / 2];
        changed.entries.erase(changed.entries.begin() + changed.entries.size() / 2);
        db::writeList(*d, changed);
        changed.entries.push_back(entry);
        db::writeList(*d, changed);
    }
    std::printf("write one changed favorite %.0fms each\n", (now() - t) / 40);
    struct stat st;
    if (stat(argv[1], &st) == 0) std::printf("database %ld KB (log not counted)\n", long(st.st_size / 1024));
    std::printf("differences: %d\n", bad);
    return bad ? 1 : 0;
}
