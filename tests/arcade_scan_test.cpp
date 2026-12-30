// Host-side check that LibraryScan records Arcade in the game database the way docs/ARCADE.md plans
// it: the games that actually work (core, ROM zip and CRCs all present — judged by the same
// check the diagnostic table uses), each once however many volumes hold it, sorted by name —
// plus one list per manufacturer and per category, with a catalogue naming them.
//
// Build and run:  make -C tests

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "../src/device/ArcadeScan.h"
#include "../src/device/GameDatabase.h"
#include "../src/device/LibraryScan.h"
#include "../src/device/db/Cache.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-58s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

void touch(const std::string &path) {
    std::system(("mkdir -p \"$(dirname '" + path + "')\" && : > '" + path + "'").c_str());
}

void write(const std::string &path, const std::string &content) {
    std::system(("mkdir -p \"$(dirname '" + path + "')\"").c_str());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

void u16(std::string &b, unsigned v) { b += char(v & 0xFF); b += char((v >> 8) & 0xFF); }
void u32(std::string &b, unsigned v) { u16(b, v & 0xFFFF); u16(b, v >> 16); }

// Central directory plus end record only — all Archive::list() ever reads (see mra_file_test).
std::string zipWith(const std::string &name, unsigned crc) {
    std::string central("PK\x01\x02", 4);
    for (int i = 0; i < 6; ++i) u16(central, 0);
    u32(central, crc);
    u32(central, 0);
    u32(central, 0);
    u16(central, unsigned(name.size()));
    for (int i = 0; i < 4; ++i) u16(central, 0);
    u32(central, 0);
    u32(central, 0);
    central += name;

    std::string end("PK\x05\x06", 4);
    u16(end, 0); u16(end, 0); u16(end, 1); u16(end, 1);
    u32(end, unsigned(central.size()));
    u32(end, 0);
    u16(end, 0);
    return central + end;
}

std::string mra(const std::string &rbf, const std::string &zip,
                const std::string &manufacturer = "", const std::string &category = "") {
    std::string out = "<misterromdescription><name>x</name>";
    if (!manufacturer.empty()) out += "<manufacturer>" + manufacturer + "</manufacturer>";
    if (!category.empty()) out += "<category>" + category + "</category>";
    return out + "<rbf>" + rbf + "</rbf><rom index=\"1\" zip=\"" + zip +
           "\"><part name=\"a\" crc=\"11111111\"/></rom></misterromdescription>";
}

bool endsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool any(const std::vector<std::string> &paths, const std::string &suffix) {
    for (const std::string &p : paths)
        if (endsWith(p, suffix)) return true;
    return false;
}

const DatabaseGroup *find(const std::vector<DatabaseGroup> &groups, const std::string &name) {
    for (const DatabaseGroup &g : groups)
        if (g.name == name) return &g;
    return nullptr;
}

} // namespace

int main() {
    const std::string base = "/tmp/mister-gui-arcade-test-" + std::to_string(getpid());
    const std::string card = base + "-card";
    const std::string drive = base + "-drive";
    const std::string dir = base + "-db";
    const std::string clean = "rm -rf '" + card + "' '" + drive + "' '" + dir + "' '" + dir +
                              ".new' '" + dir + ".old'";
    std::system(clean.c_str());

    // A card with one ordinary system (a scan refuses to run with none) and an arcade tree.
    touch(card + "/_Console/NES_20200101.rbf");
    touch(card + "/games/NES/Zelda.nes");
    touch(card + "/_Arcade/cores/Arcade-Core.rbf");
    write(card + "/games/mame/good.zip", zipWith("a", 0x11111111));
    write(card + "/games/mame/badcrc.zip", zipWith("a", 0xDEADBEEF));

    write(card + "/_Arcade/Zaxxon.mra", mra("Core", "good.zip", "Sega", "Shooter"));
    write(card + "/_Arcade/Fighters/Killer Instinct.mra",
          mra("Core", "good.zip", "Rare / Nintendo", "Fighter"));
    write(card + "/_Arcade/Nameless.mra", mra("Core", "good.zip"));
    // The same category spelled two ways is one category.
    write(card + "/_Arcade/Brawler A.mra", mra("Core", "good.zip", "Capcom", "Beat 'Em Up"));
    write(card + "/_Arcade/Brawler B.mra", mra("Core", "good.zip", "CAPCOM", "Beat 'em  Up"));
    write(card + "/_Arcade/No ROM.mra", mra("Core", "missing.zip", "Sega", "Shooter"));
    write(card + "/_Arcade/Bad CRC.mra", mra("Core", "badcrc.zip", "Sega", "Shooter"));
    write(card + "/_Arcade/No Core.mra", mra("Absent", "good.zip", "Sega", "Shooter"));
    // Valid games, but in folders that are not part of the library proper.
    write(card + "/_Arcade/_Organized/Capcom/Organized Only.mra", mra("Core", "good.zip"));
    write(card + "/_Arcade/media/Media Only.mra", mra("Core", "good.zip"));
    write(card + "/_Arcade/cores/Cores Only.mra", mra("Core", "good.zip"));
    touch(card + "/_Arcade/readme.txt");

    // A second volume holding a copy of one game and one of its own. Its core is looked up on
    // that volume alone, so this one needs a core there to count.
    touch(drive + "/_Arcade/cores/Arcade-Core.rbf");
    write(drive + "/_Arcade/Zaxxon.mra", mra("Core", "good.zip", "Sega", "Shooter"));
    write(drive + "/_Arcade/Bubble Bobble.mra", mra("Core", "good.zip", "Taito", "Platform"));

    LibraryScan scan(dir);
    scan.setRomSearchOrder({card, drive});
    scan.start({card, drive});
    for (int guard = 0; !scan.finished() && guard < 10000; ++guard) scan.step();

    check(scan.state() == LibraryScan::State::Done, "the scan finishes");
    check(scan.systemsFound() == 2, "NES and Arcade are both recorded");
    check(scan.gamesFound() == 7, "one NES game plus six working .mra files");

    GameDatabase db(dir);
    db.setMountPoints({card, drive});
    check(db.load(), "the database loads");

    const DatabaseSystem *arcade = nullptr;
    for (const DatabaseSystem &s : db.systems())
        if (s.key == "Arcade") arcade = &s;
    check(arcade != nullptr, "Arcade is a catalogue entry");
    check(arcade && arcade->group == "Arcade", "in its own group");
    check(arcade && arcade->core.empty(), "with no single core");
    check(arcade && arcade->count == 6, "counting only games that work, each only once");

    const std::vector<std::string> paths = db.pathsFor("Arcade");
    check(paths.size() == 6, "six paths read back");
    check(any(paths, "/_Arcade/Bubble Bobble.mra"), "a game on the second volume is found");
    check(any(paths, "/_Arcade/Fighters/Killer Instinct.mra"), "a game in a subfolder is found");
    check(any(paths, "/_Arcade/Zaxxon.mra"), "a game on both volumes is there");
    check(any(paths, "/_Arcade/Nameless.mra"), "a game with no metadata is there too");
    check(!any(paths, "No ROM.mra"), "a game whose ROM zip is missing is left out");
    check(!any(paths, "Bad CRC.mra"), "a game whose ROM fails its CRC is left out");
    check(!any(paths, "No Core.mra"), "a game whose core is not installed is left out");
    check(!any(paths, "Organized Only.mra") && !any(paths, "Media Only.mra") &&
              !any(paths, "Cores Only.mra"),
          "cores, media and _Organized are not listed");
    check(paths.size() == 6 && paths[0].find("Brawler A") != std::string::npos,
          "sorted by name");

    // --- the groups --------------------------------------------------------------------
    const std::vector<DatabaseGroup> makers = db.groupsFor(GameDatabase::kArcadeManufacturers);
    const std::vector<DatabaseGroup> categories = db.groupsFor(GameDatabase::kArcadeCategories);
    check(makers.size() == 5, "five manufacturers, counting the unknown one");
    check(categories.size() == 5, "five categories, counting the uncategorized one");

    const DatabaseGroup *sega = find(makers, "Sega");
    check(sega && sega->count == 1, "Sega has its one working game, the broken ones uncounted");
    const DatabaseGroup *rare = find(makers, "Rare / Nintendo");
    check(rare && rare->key.find('/') == std::string::npos && rare->key.find(' ') == std::string::npos,
          "a manufacturer with a slash gets a filename-safe key");
    check(find(makers, "(Unknown)") && find(makers, "(Unknown)")->count == 1,
          "a game with no manufacturer lands in (Unknown)");
    check(find(categories, "(Uncategorized)") != nullptr, "and in (Uncategorized) likewise");

    const std::vector<std::string> sega1 = sega ? db.pathsFor(sega->key) : std::vector<std::string>();
    check(sega1.size() == 1 && endsWith(sega1[0], "/_Arcade/Zaxxon.mra"),
          "a group's list reads back with the ordinary pathsFor()");
    const std::vector<std::string> fighters =
        find(categories, "Fighter") ? db.pathsFor(find(categories, "Fighter")->key)
                                    : std::vector<std::string>();
    check(fighters.size() == 1 && endsWith(fighters[0], "Killer Instinct.mra"),
          "a category's list too");
    check(db.systems().size() == 2, "groups are not catalogue systems");

    const DatabaseGroup *brawl = find(categories, "Beat 'Em Up");
    check(brawl && brawl->count == 2, "two spellings of one category are one group");
    const DatabaseGroup *capcom = find(makers, "Capcom");
    check(capcom && capcom->count == 2 && !find(makers, "CAPCOM"),
          "and likewise a manufacturer, shown under the first spelling");

    // --- a partial scan: only the chosen systems are read again, the rest of the saved game list is carried over --------
    {
        touch(card + "/games/NES/Metroid.nes");                                      // appeared after the saved list was made
        write(card + "/_Arcade/Late.mra", mra("Core", "good.zip", "Sega", "Shooter"));
        auto reload = [&](GameDatabase &d) { d.setMountPoints({card, drive}); return d.load(); };
        auto run = [&](LibraryScan &sc) { for (int guard = 0; !sc.finished() && guard < 10000; ++guard) sc.step(); };
        auto countOf = [](const GameDatabase &d, const std::string &key) -> size_t {
            for (const DatabaseSystem &sys : d.systems()) if (sys.key == key) return sys.count;
            return 0;
        };
        const std::vector<std::string> arcadeBefore = db.pathsFor("Arcade");
        {
            LibraryScan nesOnly(dir);
            nesOnly.setRomSearchOrder({card, drive});
            nesOnly.start({card, drive}, {"NES"});
            run(nesOnly);
            check(nesOnly.state() == LibraryScan::State::Done, "partial: the scan of NES alone finishes");
            check(nesOnly.systemsFound() == 1, "partial: one system was rebuilt");
            GameDatabase after(dir);
            check(reload(after), "partial: the database loads");
            check(countOf(after, "NES") == 2, "partial: the new NES game is there");
            check(after.pathsFor("Arcade") == arcadeBefore, "partial: Arcade is carried over as it was (the new .mra is not picked up)");
            check(after.groupsFor(GameDatabase::kArcadeManufacturers).size() == 5 && after.groupsFor(GameDatabase::kArcadeCategories).size() == 5,
                  "partial: the Arcade manufacturer and category lists are carried over");
            const std::vector<DatabaseGroup> keptMakers = after.groupsFor(GameDatabase::kArcadeManufacturers);   // a named vector: find() returns a pointer into it
            const DatabaseGroup *segaKept = find(keptMakers, "Sega");
            check(segaKept && segaKept->count == 1 && after.pathsFor(segaKept->key).size() == 1, "partial: a carried group's list reads back");
            check(after.systems().size() == 2, "partial: both systems are still in the catalogue");
        }
        {
            LibraryScan arcadeOnly(dir);
            arcadeOnly.setRomSearchOrder({card, drive});
            arcadeOnly.start({card, drive}, {"Arcade"});
            run(arcadeOnly);
            check(arcadeOnly.state() == LibraryScan::State::Done, "partial: the scan of Arcade alone finishes");
            GameDatabase after(dir);
            check(reload(after), "partial: the database loads again");
            check(countOf(after, "Arcade") == arcadeBefore.size() + 1 && any(after.pathsFor("Arcade"), "/_Arcade/Late.mra"), "partial: Arcade picks up the new game when it is chosen");
            check(countOf(after, "NES") == 2, "partial: NES is carried over");
            const std::vector<DatabaseGroup> newMakers = after.groupsFor(GameDatabase::kArcadeManufacturers);
            const DatabaseGroup *sega2 = find(newMakers, "Sega");
            check(sega2 && sega2->count == 2, "partial: the rebuilt Arcade groups count it");
        }
        {   // keys are compared without regard to case
            LibraryScan lower(dir);
            lower.setRomSearchOrder({card, drive});
            lower.start({card, drive}, {"nes"});
            run(lower);
            check(lower.state() == LibraryScan::State::Done && lower.systemsFound() == 1, "partial: a system key is matched without regard to case");
        }
        {   // no saved game list: nothing to carry over, the scan says so instead of writing a list with one system
            const std::string none = dir + "-none";
            std::system(("rm -rf '" + none + "' '" + none + ".new' '" + none + ".old'").c_str());
            LibraryScan empty(none);
            empty.start({card, drive}, {"NES"});
            run(empty);
            check(empty.state() == LibraryScan::State::Failed && empty.error().find("saved game list") != std::string::npos, "partial: without a saved game list it fails with a clear message");
            std::system(("rm -rf '" + none + "' '" + none + ".new' '" + none + ".old'").c_str());
        }
        std::system(("rm -f '" + card + "/games/NES/Metroid.nes' '" + card + "/_Arcade/Late.mra'").c_str());
    }

    // --- a machine with only arcade games ------------------------------------------------
    {
        std::system(clean.c_str());
        touch(card + "/_Arcade/cores/Arcade-Core.rbf");
        write(card + "/games/mame/good.zip", zipWith("a", 0x11111111));
        write(card + "/_Arcade/Zaxxon.mra", mra("Core", "good.zip", "Sega", "Shooter"));

        LibraryScan only(dir);
        only.setRomSearchOrder({card});
        only.start({card});
        for (int guard = 0; !only.finished() && guard < 10000; ++guard) only.step();
        check(only.state() == LibraryScan::State::Done,
              "a machine with only arcade games can still be scanned");
        check(only.gamesFound() == 1, "and finds its game");
    }


    // --- Extra games: an _Extra folder is a second arcade folder with a cores folder of its own ----------------------------
    {
        const std::string extra = base + "-extra";
        const std::string edb = base + "-extradb";
        std::system(("rm -rf '" + extra + "' '" + edb + "' '" + edb + ".new' '" + edb + ".old'").c_str());
        touch(extra + "/_Console/NES_20200101.rbf");
        touch(extra + "/games/NES/Zelda.nes");
        write(extra + "/games/mame/good.zip", zipWith("a", 0x11111111));
        touch(extra + "/_Arcade/cores/Arcade-Core.rbf");
        touch(extra + "/_Arcade/cores/Arcade-OnlyOfficial.rbf");
        touch(extra + "/_Extra/cores/Core_20261101.rbf");
        write(extra + "/_Arcade/Pac.mra", mra("Core", "good.zip", "Namco", "Maze"));
        write(extra + "/_Extra/Pac.mra", mra("Core", "good.zip", "Namco", "Maze"));            // the same file name, another folder
        write(extra + "/_Extra/Only Extra.mra", mra("Core", "good.zip", "Rare", "Fighter"));
        write(extra + "/_Extra/Needs Official Core.mra", mra("OnlyOfficial", "good.zip"));     // its core is not in _Extra/cores
        write(extra + "/_Extra/cores/Cores Only.mra", mra("Core", "good.zip"));
        write(extra + "/_Extra/media/Media Only.mra", mra("Core", "good.zip"));

        LibraryScan scan2(edb);
        scan2.setRomSearchOrder({extra});
        scan2.start({extra});
        for (int guard = 0; !scan2.finished() && guard < 10000; ++guard) scan2.step();
        check(scan2.state() == LibraryScan::State::Done, "extra: the scan finishes");

        GameDatabase db2(edb);
        db2.setMountPoints({extra});
        check(db2.load(), "extra: the database loads");
        const std::vector<std::string> p2 = db2.pathsFor("Arcade");
        check(any(p2, "/_Extra/Only Extra.mra"), "extra: a game in _Extra is in the library");
        check(any(p2, "/_Extra/Pac.mra") && any(p2, "/_Arcade/Pac.mra"), "extra: the same file name in _Arcade and _Extra is two games");
        check(!any(p2, "Needs Official Core.mra"), "extra: a game needs the core of its own folder, not one of _Arcade");
        check(!any(p2, "Cores Only.mra") && !any(p2, "Media Only.mra"), "extra: cores and media folders of _Extra are not listed");
        check(p2.size() == 3, "extra: exactly the three working games");
        std::system(("rm -rf '" + extra + "' '" + edb + "' '" + edb + ".new' '" + edb + ".old'").c_str());
    }

    {   // The saved check: a second run reads nothing again; a changed or new file is read again.
        const std::string own = base + "-cachecard";
        const std::string cacheFile = own + "-cache/cache.db";
        const auto wipe = [&] { std::system(("rm -rf '" + own + "' '" + own + "-cache'").c_str()); };
        wipe();
        touch(own + "/_Arcade/cores/Arcade-Core.rbf");
        write(own + "/games/mame/good.zip", zipWith("a", 0x11111111));
        write(own + "/_Arcade/One.mra", mra("Core", "good.zip"));
        write(own + "/_Arcade/Two.mra", mra("Core", "good.zip"));
        write(own + "/_Arcade/Three.mra", mra("Core", "later.zip"));
        db::cache::setFile(cacheFile);
        const auto run = [&](ArcadeScan &scan) {
            scan.setCaching(true);
            scan.start({own}, {own});
            for (int guard = 0; scan.running() && guard < 100000; ++guard) scan.step();
        };
        const auto working = [](const ArcadeScan &scan) {
            size_t n = 0;
            for (const ArcadeEntry &e : scan.entries()) if (e.mightWork()) ++n;
            return n;
        };
        ArcadeScan first;
        run(first);
        check(first.cacheHits() == 0 && first.cacheMisses() == 3 && working(first) == 2, "cache: the first run reads every game");
        ArcadeScan second;
        run(second);
        check(second.cacheMisses() == 0 && second.cacheHits() == 3 && working(second) == 2, "cache: the second run reads nothing again");
        write(own + "/games/mame/later.zip", zipWith("a", 0x11111111));
        ArcadeScan third;
        run(third);
        check(third.cacheMisses() == 1 && working(third) == 3, "cache: a new ROM zip is noticed, only that game is read again");
        write(own + "/games/mame/good.zip", zipWith("a", 0xDEADBEEF) + "padding");
        ArcadeScan fourth;
        run(fourth);
        check(fourth.cacheMisses() == 2 && working(fourth) == 1, "cache: a changed ROM zip is checked again, its games are broken");
        db::cache::setFile("");   // closes it, so it can be spoiled and opened again
        std::system(("rm -f '" + cacheFile + "'.ram*").c_str());   // as after a restart: only the card's file is left
        write(cacheFile, std::string(8192, 'x'));
        db::cache::setFile(cacheFile);
        ArcadeScan fifth;
        run(fifth);
        check(fifth.cacheHits() == 0 && working(fifth) == 1, "cache: a damaged file means checking everything");
        ArcadeScan sixth;
        run(sixth);
        check(sixth.cacheHits() == 3, "cache: ... and is made anew");
        check(LibraryScan::clearArcadeCache(), "cache: it can be cleared");
        ArcadeScan seventh;
        run(seventh);
        check(seventh.cacheHits() == 0 && seventh.cacheMisses() == 3, "cache: cleared, every game is checked again");
        db::cache::setFile("");
        wipe();
    }

    std::system(clean.c_str());
    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
