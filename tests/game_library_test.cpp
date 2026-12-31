// The two sides of the library give the same answers for the same game list, the switch counts only in developer mode, and the database keeps what
// is written into it (docs/MILESTONES.md, milestone 1).

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/device/DbGameDatabase.h"
#include "../src/device/DbImport.h"
#include "../src/device/Favorites.h"
#include "../src/device/GameLibrary.h"
#include "../src/device/History.h"
#include "../src/device/Playlists.h"
#include "../src/device/VersionChoice.h"
#include "Version.h"

namespace {
void write(const std::string &file, const std::string &text) { std::ofstream(file, std::ios::trunc) << text; }

void same(GameLibrary &flat, GameLibrary &database) {
    assert(flat.load() == database.load());
    assert(flat.systems().size() == database.systems().size());
    for (size_t i = 0; i < flat.systems().size(); ++i) {
        const GameSystem &a = flat.systems()[i], &b = database.systems()[i];
        assert(a.name == b.name && a.group == b.group && a.dbKey == b.dbKey && a.romDirs == b.romDirs && a.mediaDirs == b.mediaDirs);
        assert(flat.pathsOf(a) == database.pathsOf(b));
    }
}
}  // namespace

int main() {
    char name[] = "/tmp/game-library-test-XXXXXX";
    assert(mkdtemp(name));
    const std::string root = name, list = root + "/gamesdb";

    mkdir((root + "/games").c_str(), 0755);
    mkdir((root + "/games/SNES").c_str(), 0755);
    mkdir(list.c_str(), 0755);
    write(list + "/roots.tsv", std::string(kGamesDbHeader) + "\n0\t" + root + "\tgames/SNES\n1\t/nowhere\tgames/NES\n");
    write(list + "/catalog.tsv", std::string(kGamesDbHeader) + "\nSNES\tSuper Nintendo\tConsoles\t_Console/SNES\t0\t2\t0\tgames/SNES\n");
    write(list + "/SNES.tsv", "0\tgames/SNES/Alpha (USA).sfc\n0\tgames/SNES/Beta.sfc\n1\tgames/SNES/Away.sfc\n");

    db::Database *d = db::open(list + ".db");
    assert(d && db::schemaVersion(*d) == db::supportedSchemaVersion());
    assert(dbimport::importGameList(*d, list));
    assert(db::files(*d, "SNES").size() == 3);   // a game on a drive that is not connected keeps its row

    GameLibrary flat(list, false), database(list, true);
    assert(!flat.usingSqlite() && database.usingSqlite());
    same(flat, database);
    assert(flat.pathsOf(flat.systems().front()).size() == 2);

    // A renamed game (docs/CURATION.md): the database side lists the new name once its lists are dropped, also from the kept groups.
    {
        const auto titles = [&](bool organize) {
            std::string out;
            for (const Game &game : database.gamesOf(database.systems().front(), organize)) out += game.name + "|";
            return out;
        };
        assert(titles(true) == "Alpha|Beta|");
        std::string beta;
        for (const db::Identity &file : db::identities(*d))
            if (file.path == root + "/games/SNES/Beta.sfc") beta = file.game;
        db::Change change;
        db::Outcome done;
        assert(!beta.empty() && db::setGameName(*d, beta, "Aaa Beta", change, done) == db::Curate::Done);
        assert(titles(true) == "Alpha|Beta|");   // what was built stays until it is dropped
        database.dropGames();
        assert(titles(true) == "Aaa Beta|Alpha|" && titles(false) == "Aaa Beta|Alpha (USA)|");
        const Game &renamed = database.gamesOf(database.systems().front(), true).front();
        assert(renamed.fileName() == "Beta" && renamed.entry == beta);
        assert(db::setGameName(*d, beta, "", change, done) == db::Curate::Done);
        database.dropGames();
        assert(titles(true) == "Alpha|Beta|");
    }

    // A game taken out of the saved list: the same on both sides, and the row on the missing drive stays.
    GameDatabase files(list);
    DbGameDatabase stored(list + ".db", list + ".work", false);
    assert(files.load() && stored.load());
    assert(files.removeSystemGame("SNES", root + "/games/SNES/Beta.sfc"));
    assert(stored.removeSystemGame("SNES", root + "/games/SNES/Beta.sfc"));
    assert(files.pathsFor("SNES") == stored.pathsFor("SNES"));
    assert(db::files(*d, "SNES").size() == 2);

    // "Build game list" on the database side: the scan's own calls, then the database holds the result and nothing else.
    {
        DbGameDatabase scan(root + "/scan.db", root + "/scan.work", false);
        auto build = [&](bool withSnes) {
            assert(scan.beginWrite({root}));
            DatabaseSystem snes;
            snes.key = "SNES"; snes.name = "Super Nintendo"; snes.group = "Consoles"; snes.dir = root + "/games/SNES";
            if (withSnes) assert(scan.writeSystem(snes, {root + "/games/SNES/Alpha (USA).sfc", root + "/games/SNES/Beta.sfc"}));
            DatabaseSystem arcade;
            arcade.key = "Arcade"; arcade.name = "Arcade"; arcade.group = "Arcade"; arcade.dir = root + "/games/SNES";
            assert(scan.writeSystem(arcade, {root + "/games/SNES/a.mra"}));
            assert(scan.writeGroupList("Arcade-Manufacturer-Capcom", {root + "/games/SNES/a.mra"}));
            assert(scan.writeGroupCatalog(GameDatabase::kArcadeManufacturers, {{"Capcom", 1, "Arcade-Manufacturer-Capcom"}}));
            assert(scan.finishWrite());
            assert(scan.load());
        };
        build(true);
        assert(scan.systems().size() == 2 && scan.pathsFor("SNES").size() == 2);
        assert(scan.groupsFor(GameDatabase::kArcadeManufacturers).size() == 1 && scan.pathsFor("Arcade-Manufacturer-Capcom").size() == 1);
        build(true);
        assert(scan.pathsFor("SNES").size() == 2);
        build(false);   // the folder is gone: so are its rows
        assert(scan.systems().size() == 1 && scan.pathsFor("SNES").empty());
        assert(db::files(*db::open(root + "/scan.db"), "SNES").empty());
    }

    // Lists keep their order.
    write(root + "/favorites.txt", "SNES\t/b\tB\nSNES\t/a\tA\n");
    Favorites favorites;
    assert(favorites.load(root + "/favorites.txt") && favorites.storeIn(*d));
    const std::vector<db::Entry> entries = db::entries(*d, "favorites");
    assert(entries.size() == 2 && entries[0].path == "/b" && entries[1].path == "/a");

    // Writing a changed list: removals, additions and a move to the front all end up in the new order.
    for (const std::string &order : {"abcd", "acd", "acde", "eacd", "dcae", "", "ab", "aba"}) {
        db::List list{"order", "playlist", "Order", "", {}};
        for (char c : order) list.entries.push_back({"SNES", std::string("/") + c, std::string(1, c)});
        assert(db::writeList(*d, list));
        std::string got;
        for (const db::Entry &e : db::entries(*d, "order")) got += e.name;
        assert(got == order);
    }
    assert(db::removeList(*d, "order"));

    // The stores in database mode, with the device's own file names (nothing is read from or written to them): what one instance writes, a new one reads.
    storage::useDatabaseForTest(root + "/stores.db");
    {
        Favorites a;
        a.load();
        assert(a.size() == 0);
        a.toggle("SNES", "/g/one.sfc", "One");
        a.toggle("SNES", "/g/two.sfc", "Two");
        a.toggle("SNES", "/g/one.sfc", "One");   // off again
        Favorites b;
        b.load();
        assert(b.size() == 1 && b.contains("/g/two.sfc"));

        History h;
        h.load();
        h.remember("SNES", "/g/one.sfc", "One");
        h.remember("SNES", "/g/two.sfc", "Two");
        h.remember("SNES", "/g/one.sfc", "One");
        History again;
        again.load();
        assert(again.size() == 2 && again.entries()[0].path == "/g/one.sfc");
        assert(again.forget({"/g/one.sfc"}));
        h.load();
        assert(h.size() == 1);

        Playlists p;
        p.load();
        std::string id;
        assert(p.create("Racing", "star", id) == Playlists::Result::Ok);
        assert(p.add(id, "SNES", "/g/one.sfc", "One") == Playlists::Result::Ok);
        assert(p.add(id, "SNES", "/g/two.sfc", "Two") == Playlists::Result::Ok);
        assert(p.add(id, "SNES", "/g/one.sfc", "One") == Playlists::Result::Duplicate);
        assert(p.rename(id, "Racers") == Playlists::Result::Ok && p.setIcon(id, "flag") == Playlists::Result::Ok);
        Playlists q;
        q.load();
        assert(q.lists().size() == 1 && q.lists()[0].name == "Racers" && q.lists()[0].icon == "flag");
        assert(q.lists()[0].entries.size() == 2 && q.lists()[0].entries[0].path == "/g/one.sfc");
        assert(q.removePaths(id, {"/g/one.sfc"}) == Playlists::Result::Ok);
        p.load();
        assert(p.lists()[0].entries.size() == 1);
        assert(p.remove(id) == Playlists::Result::Ok);
        q.load();
        assert(q.lists().empty());

        VersionChoice v;
        v.load();
        assert(v.remember("SNES", "One", "/g/one (USA).sfc") && v.remember("SNES", "One", "/g/one (Europe).sfc"));
        VersionChoice w;
        w.load();
        assert(w.lookup("SNES", "One", {"/g/one (USA).sfc", "/g/one (Europe).sfc"}) == "/g/one (Europe).sfc");
    }

    // The settings backup: the lists are written from the database in their file form, and restored files are taken over once.
    {
        db::Database *stores = storage::database();
        assert(dbimport::exportLists(*d, root) && dbimport::restored(*stores, root + "/restored", root));   // no marker: nothing happens
        assert(db::entries(*stores, "favorites").size() == 1);
        write(root + "/restored", "favorites.txt\n");
        assert(dbimport::restored(*stores, root + "/restored", root));
        const std::vector<db::Entry> restored = db::entries(*stores, "favorites");
        assert(restored.size() == 2 && restored[0].path == "/b" && restored[1].path == "/a");
        assert(access((root + "/restored").c_str(), F_OK) != 0);
    }

    assert(std::system(("rm -rf '" + root + "'").c_str()) == 0);
    std::puts("game library: ok");
    return 0;
}
