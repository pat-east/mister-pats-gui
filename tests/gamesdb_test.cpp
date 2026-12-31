// Host-side checks for the game database and the catalogue rules.
//
// The database is state on disk that survives restarts, so the things worth pinning down are
// the ones that only show up later: that what was written reads back identically, that paths
// stay relative to the right root, that a database from an older layout is refused rather
// than misread, and that a rescan does not leave systems behind that have since gone.
//
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "../src/device/CoreIndex.h"
#include "../src/device/GameDatabase.h"
#include "../src/device/GameLibrary.h"
#include "../src/device/SystemCatalog.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-58s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string scratch() {
    const char *base = std::getenv("TMPDIR");
    std::string dir = std::string(base ? base : "/tmp") + "/mister-pat-gamesdb-test";
    std::string cmd = "rm -rf '" + dir + "' && mkdir -p '" + dir + "'";
    if (std::system(cmd.c_str()) != 0) std::printf("  (could not prepare %s)\n", dir.c_str());
    return dir;
}

// `root` matters: the database recognises a drive again by the directory of its largest
// system, so that directory has to actually sit under the root being written.
DatabaseSystem makeSystem(const std::string &root, const std::string &key,
                          const std::string &name, bool disc) {
    DatabaseSystem system;
    system.key = key;
    system.name = name;
    system.group = "Consoles";
    system.core = "_Console/" + key;
    system.dir = root + "/games/" + key;
    system.discBased = disc;
    return system;
}

bool fileExists(const std::string &path) {
    std::ifstream in(path);
    return bool(in);
}

} // namespace

int main() {
    const std::string dir = scratch();

    // Two scratch volumes standing in for a card and a drive. They have to exist: a root is
    // only accepted if the library it recorded can still be found on it.
    const std::string card = dir + "-card";
    const std::string drive = dir + "-drive";
    std::system(("rm -rf '" + card + "' '" + drive + "' && mkdir -p '" + card +
                 "/games/NES' '" + drive + "/games/PSX'").c_str());
    const std::vector<std::string> roots = {card, drive};

    // --- round trip -------------------------------------------------------------------
    {
        GameDatabase db(dir);
        db.setMountPoints(roots);
        check(!db.exists(), "an empty directory holds no database");

        check(db.beginWrite(roots), "beginWrite succeeds");
        db.writeSystem(makeSystem(drive, "PSX", "PlayStation", true),
                       {drive + "/games/PSX/Wipeout", drive + "/games/PSX/Tekken 3"});
        db.writeSystem(makeSystem(card, "NES", "NES", false), {card + "/games/NES/Zelda.nes"});
        check(db.finishWrite(), "finishWrite succeeds");
    }

    {
        GameDatabase db(dir);
        db.setMountPoints(roots);
        check(db.exists(), "the written database is recognised");
        check(db.load(), "the written database loads");
        check(db.systems().size() == 2, "both systems come back");
        check(db.totalGames() == 3, "the game count is right");

        const std::vector<std::string> psx = db.pathsFor("PSX");
        check(psx.size() == 2, "a system's list is read on demand");
        check(psx.size() == 2 && psx[0] == drive + "/games/PSX/Wipeout",
              "absolute paths are reconstructed from the root");

        const std::vector<std::string> nes = db.pathsFor("NES");
        check(nes.size() == 1 && nes[0] == card + "/games/NES/Zelda.nes",
              "a second root resolves to its own mount point");

        check(db.pathsFor("SATURN").empty(), "an unknown system yields nothing");

        bool discFlag = false;
        for (const DatabaseSystem &s : db.systems())
            if (s.key == "PSX") discFlag = s.discBased;
        check(discFlag, "the disc-based flag survives a round trip");
    }

    // --- one file per system, not one big one -----------------------------------------
    check(fileExists(dir + "/PSX.tsv") && fileExists(dir + "/NES.tsv"),
          "each system has its own file");
    check(fileExists(dir + "/catalog.tsv") && fileExists(dir + "/roots.tsv"),
          "catalogue and roots are separate");

    // --- a rescan must not leave orphans ----------------------------------------------
    {
        GameDatabase db(dir);
        db.setMountPoints(roots);
        check(db.beginWrite(roots), "rescan starts");
        db.writeSystem(makeSystem(card, "NES", "NES", false), {card + "/games/NES/Zelda.nes"});
        check(db.finishWrite(), "rescan finishes");
    }
    check(!fileExists(dir + "/PSX.tsv"), "a system that disappeared loses its file");
    {
        GameDatabase db(dir);
        db.setMountPoints(roots);
        db.load();
        check(db.systems().size() == 1, "and is gone from the catalogue");
    }

    // --- refuse a database from another layout ----------------------------------------
    {
        std::ofstream out(dir + "/catalog.tsv", std::ios::trunc);
        out << "#mister-pat gamesdb 99\n";
    }
    {
        GameDatabase db(dir);
        check(!db.exists(), "a future version is not claimed as usable");
        check(!db.load(), "and is refused rather than misread");
    }

    // --- catalogue rules ---------------------------------------------------------------
    check(SystemCatalog::displayName("TGFX16") == "TurboGrafx-16", "a cryptic name is mapped");
    check(SystemCatalog::displayName("Amiga") == "Amiga", "a clear name is left alone");
    check(SystemCatalog::isSystemFile("MACLC", "/media/usb0/games/MACLC/341-0740_AppleLCTwistedPair.BIN"),
          "the Macintosh LC boot ROM is a support file, not a game");
    check(SystemCatalog::isSystemFile("MACLC", "BlueSCSI Toolkit for MiSTer.dsk") && SystemCatalog::isSystemFile("MACLC", "empty_hdd.zip"),
          "the Macintosh LC toolkit disk and the empty hard disk are support files");
    check(SystemCatalog::isSystemFile("Macintosh LC", "Disk605.dsk") && !SystemCatalog::isSystemFile("MACLC", "Shufflepuck.dsk"),
          "the Macintosh LC system disk is a support file; a game next to it is not");

    check(SystemCatalog::isSystemFile("MACLC", "/media/fat/games/MACLC/MacLC.nvr") && SystemCatalog::isSystemFile("MacQuadra800", "PRAM Reset.NVR") &&
              SystemCatalog::isSystemFile("HP9K715", "hp715_default.eep") && SystemCatalog::isSystemFile("Sun-2", "Sun-2_mkidprom.py") &&
              !SystemCatalog::isSystemFile("IBMRS6K7248", "7248_SMS_v1.07.img"),
          "save memory and the Sun-2 script are no games");
    check(SystemCatalog::isSystemFile("MegaDrive", "/media/fat/games/MegaDrive/240p Test Suite.bin") &&
              SystemCatalog::isSystemFile("MegaDrive", "Joystick Test Program.bin") &&
              SystemCatalog::isSystemFile("MegaDrive", "SMB4MD.BIN"),
          "the Mega Drive test ROMs are not games");
    check(SystemCatalog::isSystemFile("SNES", "240pTestSuite-SNES.sfc") && SystemCatalog::isSystemFile("PSX", "240p Test Suite (USA).cue"),
          "the 240p Test Suite is no game on any system");
    check(SystemCatalog::isSystemFile("NES", "/media/usb0/games/NES/USA/U-Force Test (U).nes") &&
              SystemCatalog::isSystemFile("NES", "Nintendo World Class Service - Port Test Cartridge (U).nes"),
          "NES test cartridges are not games");
    check(SystemCatalog::isSystemFile("Jaguar", "Joypad-TeamTap Tester by Matthias Domin (2000) (PD) [a1].jag") &&
              SystemCatalog::isSystemFile("Atari2600", "Test Pattern (NA).a26"),
          "Jaguar and Atari 2600 testers are not games");
    check(SystemCatalog::isSystemFile("AO486", "games/AO486/drv/MFSLFN.INF") && SystemCatalog::isSystemFile("AO486", "games/AO486/drv/MFSLFN.VXD") &&
              SystemCatalog::isSystemFile("AO486", "games/AO486/drv/sysctl.exe"),
          "the DOS drivers in AO486/drv are support files");
    check(!SystemCatalog::isSystemFile("MegaDrive", "Test Drive II - The Duel (USA, Europe) (Unl).md") &&
              !SystemCatalog::isSystemFile("MegaDrive", "Toughman Contest (USA, Europe).md") &&
              !SystemCatalog::isSystemFile("NES", "Test Pattern (NA).nes"),
          "a game with Test in its name, and another system's file of the same name, stay");

    const std::vector<std::string> nesExt = SystemCatalog::extensionsFor("NES");
    check(!nesExt.empty(), "a known system has extensions");
    check(SystemCatalog::extensionsFor("SomeNewMachine").empty(),
          "an unknown system has none");

    check(SystemCatalog::looksLikeGame("Zelda.nes", nesExt), "a matching extension is a game");
    check(!SystemCatalog::looksLikeGame("Zelda.png", nesExt), "box art is not a game");
    check(SystemCatalog::looksLikeGame("Zelda.zip", nesExt), "a zip is a game everywhere");
    check(!SystemCatalog::looksLikeGame("readme", nesExt), "a file without extension is not");

    const std::vector<std::string> none;
    check(SystemCatalog::looksLikeGame("Whatever.xyz", none),
          "an unknown system keeps unknown files");
    check(!SystemCatalog::looksLikeGame("notes.txt", none),
          "an unknown system still drops obvious non-games");

    check(SystemCatalog::isIgnoredDirectory("media"), "the artwork folder is skipped");
    check(SystemCatalog::isIgnoredDirectory(".hidden"), "hidden folders are skipped");
    check(!SystemCatalog::isIgnoredDirectory("Wipeout"), "a game folder is not skipped");

    const std::vector<std::string> parents = SystemCatalog::gameParents("/media/usb0");
    check(parents.size() == 2 && parents[0] == "/media/usb0/games",
          "both library layouts are searched");

    // --- display names ------------------------------------------------------------------
    // Folder-based disc games carry dots in their titles. Cutting at the last dot turned
    // "Capcom vs. SNK - Millennium Fight 2000 Pro" into "Capcom vs" — wrong on screen, and
    // it looked for box art under that name too.
    {
        GameSystem disc;
        disc.discBased = true;
        GameSystem cart;

        const Game a = GameLibrary::makeGame(disc, "/games/PSX/Capcom vs. SNK - Millennium Fight");
        check(a.name == "Capcom vs. SNK - Millennium Fight", "a disc folder keeps its dots");

        const Game b = GameLibrary::makeGame(disc, "/games/PSX/Bio F.R.E.A.K.S");
        check(b.name == "Bio F.R.E.A.K.S", "initials survive in a folder name");

        const Game c = GameLibrary::makeGame(disc, "/games/PSX/Wipeout.chd");
        check(c.name == "Wipeout", "a single disc image still loses its extension");

        const Game d = GameLibrary::makeGame(cart, "/games/NES/Bio F.R.E.A.K.S.nes");
        check(d.name == "Bio F.R.E.A.K.S", "a cartridge file loses only its extension");

        const Game e = GameLibrary::makeGame(disc, "/games/PSX/Wipeout");
        // Artwork is not probed on disk here any more: the image worker walks this ordered list.
        check(e.boxartCandidates.size() == 2 && e.boxartCandidates[0] == "/games/PSX/media/Wipeout.jpg" &&
                  e.boxartCandidates[1] == "/games/PSX/media/Wipeout.png",
              "box art candidates follow the display name, .jpg before .png");
        check(e.background == "/games/PSX/media/Wipeout-BG.jpg" &&
                  e.backgroundCandidates.back() == "/games/PSX/media/Wipeout-BG.png",
              "so do the background candidates");
    }

    // --- artwork the scraper actually wrote is found, not just the PNG default -----------
    // The scraper writes .jpg — a third the size of a PNG, the entire reason for scraping our
    // own — but the path Game::boxart builds has to match what is really on disk, or the
    // lookup just misses. This is exactly what happened once: 641 covers were fetched,
    // written correctly, and never shown, because the path built here still said ".png".
    {
        const std::string media = dir + "-vol-a/games/PSX/media";
        std::system(("rm -rf '" + dir + "-vol-a' && mkdir -p '" + media + "'").c_str());
        std::ofstream(media + "/Wipeout.jpg").put('x');

        GameSystem disc;
        disc.discBased = true;

        const Game withJpeg = GameLibrary::makeGame(disc, dir + "-vol-a/games/PSX/Wipeout");
        check(withJpeg.boxart == media + "/Wipeout.jpg",
              "a scraped .jpg cover is the first candidate, ahead of the .png");

        // A cover placed by Console Mode, or by hand, is still a plain .png with nothing
        // beside it — it stays in the candidate list, right behind the .jpg.
        const Game pngOnly = GameLibrary::makeGame(disc, dir + "-vol-a/games/PSX/Tekken 3");
        check(pngOnly.boxartCandidates.back() == media + "/Tekken 3.png",
              "a plain .png cover stays a candidate after the .jpg");
    }

    // --- a drive that comes back at a different mount point -----------------------------
    // MiSTer numbers USB volumes in the order they appear, so the same drive can be usb0 one
    // boot and usb1 the next. Relative paths alone do not survive that: the recorded root
    // still names the old place. The probe directory is what lets it be found again.
    {
        const std::string a = dir + "-vol-a";
        const std::string b = dir + "-vol-b";
        // A handful of files, not just the directory — resolveRoots() requires a fallback
        // candidate to actually look like a library (see looksSubstantial() in
        // GameDatabase.cpp), which an empty directory does not, on purpose: that is exactly
        // what let it mismatch onto a not-yet-installed system's empty scaffolding folder.
        std::system(("rm -rf '" + a + "' '" + b + "' && mkdir -p '" + a + "/games/PSX' && "
                    "touch '" + a + "/games/PSX/a' '" + a + "/games/PSX/b' '" + a +
                    "/games/PSX/c' '" + a + "/games/PSX/d' '" + a + "/games/PSX/e'")
                       .c_str());

        {
            GameDatabase db(dir);
            db.setMountPoints({a, b});
            check(db.beginWrite({a}), "scan of a drive at its first mount point");
            db.writeSystem(makeSystem(a, "PSX", "PlayStation", true), {a + "/games/PSX/Wipeout"});
            check(db.finishWrite(), "written");
        }

        {
            GameDatabase db(dir);
            db.setMountPoints({a, b});
            db.load();
            check(!db.rootsMoved(), "an unmoved drive is not reported as moved");
            const std::vector<std::string> p = db.pathsFor("PSX");
            check(p.size() == 1 && p[0] == a + "/games/PSX/Wipeout", "paths resolve as scanned");
        }

        // The drive reappears elsewhere.
        std::system(("rm -rf '" + a + "' && mkdir -p '" + b + "/games/PSX' && "
                    "touch '" + b + "/games/PSX/a' '" + b + "/games/PSX/b' '" + b +
                    "/games/PSX/c' '" + b + "/games/PSX/d' '" + b + "/games/PSX/e'")
                       .c_str());
        {
            GameDatabase db(dir);
            db.setMountPoints({a, b});
            db.load();
            check(db.rootsMoved(), "a moved drive is recognised");
            check(db.missingRoots().empty(), "and is not reported missing");
            const std::vector<std::string> p = db.pathsFor("PSX");
            check(p.size() == 1 && p[0] == b + "/games/PSX/Wipeout",
                  "paths follow the drive to its new mount point");
        }

        // The drive is not attached at all.
        std::system(("rm -rf '" + b + "'").c_str());
        {
            GameDatabase db(dir);
            db.setMountPoints({a, b});
            db.load();
            check(db.missingRoots().size() == 1, "an absent drive is reported, not guessed at");
            check(db.pathsFor("PSX").empty(), "and yields no unreachable paths");
        }
    }

    // --- a cancelled rebuild must not destroy a working database -------------------------
    {
        const std::string a = dir + "-vol-a";
        std::system(("rm -rf '" + dir + "' '" + a + "' && mkdir -p '" + a + "/games/NES'").c_str());

        {
            GameDatabase db(dir);
            db.setMountPoints({a});
            db.beginWrite({a});
            db.writeSystem(makeSystem(a, "NES", "NES", false), {a + "/games/NES/Zelda.nes"});
            db.finishWrite();
        }

        // Start a rebuild and walk away, as cancelling from the wizard does.
        {
            GameDatabase db(dir);
            db.setMountPoints({a});
            db.beginWrite({a});
            db.writeSystem(makeSystem(a, "PSX", "PlayStation", true), {a + "/games/PSX/X"});
        }

        GameDatabase db(dir);
        db.setMountPoints({a});
        check(db.exists(), "the old database is still valid after a cancelled rebuild");
        check(db.load() && db.systems().size() == 1, "and still holds what it held");
        check(db.pathsFor("NES").size() == 1, "including its game lists");
        check(db.pathsFor("PSX").empty(), "the abandoned half is not visible");
    }

    // --- paths that would corrupt the format ---------------------------------------------
    {
        const std::string a = dir + "-vol-a";
        GameDatabase db(dir);
        db.setMountPoints({a});
        db.beginWrite({a});
        db.writeSystem(makeSystem(a, "NES", "NES", false),
                       {a + "/games/NES/good.nes", a + "/games/NES/bad\tname.nes"});
        db.finishWrite();
        check(db.pathsFor("NES").size() == 1, "a path containing a tab is dropped, not stored");
    }

    // --- the real library must not lose to a stray leftover of the same name ------------
    // The SD card can happen to have its own small "games/PSX" folder — a leftover test, a
    // homebrew demo — while the real library sits on the USB drive. Discovering the SD card
    // first must not let its stub win just because it was seen first: the found 641-game
    // PlayStation library on a real device once lost to a 3-entry leftover this way.
    {
        const std::string small = dir + "-small";
        const std::string large = dir + "-large";
        std::system(("rm -rf '" + small + "' '" + large + "' && mkdir -p '" + small +
                     "/_Console' '" + small + "/games/PSX' '" + large + "/games/PSX'")
                        .c_str());
        std::ofstream(small + "/_Console/PSX.rbf").put('x');

        for (int i = 0; i < 2; ++i)
            std::system(
                ("mkdir -p '" + small + "/games/PSX/g" + std::to_string(i) + "'").c_str());
        for (int i = 0; i < 5; ++i)
            std::system(
                ("mkdir -p '" + large + "/games/PSX/g" + std::to_string(i) + "'").c_str());

        CoreIndex cores;
        cores.scan({small, large});

        // Small root first — the exact order that used to make the stub win.
        const std::vector<CatalogEntry> found = SystemCatalog::discover({small, large}, cores);

        const CatalogEntry *psx = nullptr;
        for (const CatalogEntry &e : found)
            if (e.key == "PSX") psx = &e;

        check(psx != nullptr, "PSX is found at all");
        check(psx && psx->dir == large + "/games/PSX",
              "the larger library wins over an earlier, smaller one of the same name");
    }

    // --- amendSystem: a disc backup is listed without a scan ------------------------------
    {
        const std::string sdir = dir + "-sys", sdrive = dir + "-sys-drive";
        std::system(("rm -rf '" + sdir + "' '" + sdrive + "' && mkdir -p '" + sdrive + "/games/Saturn/Alpha' '" + sdrive + "/games/Saturn/Zulu'").c_str());
        const std::vector<std::string> sroots = {sdrive};
        {
            GameDatabase db(sdir);
            db.setMountPoints(sroots);
            db.beginWrite(sroots);
            DatabaseSystem saturn;
            saturn.key = "Saturn"; saturn.name = "Saturn"; saturn.group = "Consoles"; saturn.dir = sdrive + "/games/Saturn";
            db.writeSystem(saturn, {sdrive + "/games/Saturn/Alpha", sdrive + "/games/Saturn/Zulu"});
            db.finishWrite();
        }
        GameDatabase db(sdir);
        db.setMountPoints(sroots);
        db.load();
        bool listed = false;
        check(db.amendSystem("saturn", sdrive + "/games/Saturn/Mike (Europe)", &listed) && listed, "a backup is listed in its system");
        const std::vector<std::string> paths = db.pathsFor("Saturn");
        check(paths.size() == 3 && paths[1] == sdrive + "/games/Saturn/Mike (Europe)", "it sits in alphabetical order");
        check(db.amendSystem("Saturn", sdrive + "/games/Saturn/Mike (Europe)", &listed) && listed && db.pathsFor("Saturn").size() == 3, "listing it twice changes nothing");
        check(db.totalGames() == 3, "the catalogue counts it");
        check(db.amendSystem("Saturn", "/media/elsewhere/games/Saturn/X", &listed) && !listed, "a drive the database does not know is left to a scan");
        check(db.amendSystem("PSX", sdrive + "/games/PSX/Y", &listed) && !listed, "a system the database does not know is left to a scan");
    }

    // --- amendArcade: the saved Arcade lists follow an Extra Core without a scan --------------
    {
        const std::string adir = dir + "-arcade";
        const std::string acard = dir + "-arcade-card";
        const std::string adrive = dir + "-arcade-drive";
        std::system(("rm -rf '" + adir + "' '" + acard + "' '" + adrive + "' && mkdir -p '" + acard + "/_Arcade' '" + acard + "/_Extra' '" + adrive + "/_Arcade'").c_str());
        const std::vector<std::string> aroots = {acard, adrive};
        auto lines = [](const std::string &file) {
            std::vector<std::string> out;
            std::ifstream in(file);
            std::string line;
            while (std::getline(in, line)) out.push_back(line);
            return out;
        };

        {   // a library with two official games on the card and one on a drive
            GameDatabase db(adir);
            db.setMountPoints(aroots);
            db.beginWrite(aroots);
            DatabaseSystem arcade;
            arcade.key = "Arcade"; arcade.name = "Arcade"; arcade.group = "Arcade"; arcade.dir = acard + "/_Arcade";
            const std::string a = acard + "/_Arcade/Alpha.mra", c = acard + "/_Arcade/Charlie.mra", z = adrive + "/_Arcade/Zulu.mra";
            db.writeSystem(arcade, {a, c, z});
            db.writeGroupList("Arcade-Manufacturer-Capcom", {a, z});
            db.writeGroupList("Arcade-Manufacturer-Konami", {c});
            db.writeGroupCatalog(GameDatabase::kArcadeManufacturers, {{"Capcom", 2, "Arcade-Manufacturer-Capcom"}, {"Konami", 1, "Arcade-Manufacturer-Konami"}});
            db.writeGroupList("Arcade-Category-Fighter", {a, c, z});
            db.writeGroupCatalog(GameDatabase::kArcadeCategories, {{"Fighter", 3, "Arcade-Category-Fighter"}});
            db.finishWrite();
        }

        GameDatabase db(adir);
        db.setMountPoints(aroots);
        check(db.load(), "an Arcade database loads");
        bool changed = false;

        ArcadeChange change;   // Extra Core: two games, a known manufacturer and a new one, one new category
        change.add = {{acard + "/_Extra/Killer Instinct (v1.5d).mra", "Midway", "Fighter"},
                      {acard + "/_Extra/Bravo.mra", "Capcom", "Platform"}};
        check(db.amendArcade(change, &changed) && changed, "adding two games succeeds and changes files");
        std::vector<std::string> list = db.pathsFor("Arcade");
        check(list.size() == 5, "Arcade.tsv has the two new games");
        check(list.size() == 5 && list[0] == acard + "/_Arcade/Alpha.mra" && list[1] == acard + "/_Extra/Bravo.mra" &&
              list[2] == acard + "/_Arcade/Charlie.mra" && list[3] == acard + "/_Extra/Killer Instinct (v1.5d).mra" && list[4] == adrive + "/_Arcade/Zulu.mra",
              "the list stays in file-name order across folders and drives");
        check(db.pathsFor("Arcade-Manufacturer-Capcom").size() == 3, "an existing manufacturer takes the game");
        std::vector<DatabaseGroup> makers = db.groupsFor(GameDatabase::kArcadeManufacturers);
        check(makers.size() == 3 && makers[0].name == "Capcom" && makers[0].count == 3 && makers[1].name == "Konami" && makers[2].name == "Midway" && makers[2].count == 1,
              "a new manufacturer gets its list and a catalogue line in order");
        check(fileExists(adir + "/Arcade-Manufacturer-Midway.tsv"), "the new manufacturer's list exists");
        std::vector<DatabaseGroup> cats = db.groupsFor(GameDatabase::kArcadeCategories);
        check(cats.size() == 2 && cats[0].name == "Fighter" && cats[0].count == 4 && cats[1].name == "Platform" && cats[1].count == 1, "categories likewise");
        size_t arcadeCount = 0;
        for (const DatabaseSystem &sys : db.systems()) if (sys.key == "Arcade") arcadeCount = sys.count;
        check(arcadeCount == 5, "the catalogue's Arcade count follows");

        // the same change again writes nothing
        changed = true;
        std::string before = lines(adir + "/Arcade.tsv").size() ? lines(adir + "/Arcade.tsv").front() : "";
        check(db.amendArcade(change, &changed) && !changed, "adding games that are listed already changes nothing");
        check((lines(adir + "/Arcade.tsv").size() ? lines(adir + "/Arcade.tsv").front() : "") == before, "and the file is as it was");

        // a drive that is not connected keeps its rows
        {
            GameDatabase away(adir);
            away.setMountPoints({acard});   // the drive is gone this time
            away.load();
            ArcadeChange one;
            one.add = {{acard + "/_Extra/Delta.mra", "Konami", "Fighter"}};
            check(away.amendArcade(one, &changed), "an amendment works with a drive missing");
            bool zuluRow = false;
            for (const std::string &l : lines(adir + "/Arcade.tsv")) if (l.find("Zulu.mra") != std::string::npos) zuluRow = true;
            check(zuluRow, "the rows of the missing drive are kept");
        }

        // removing the Extra Core games takes them out of every list; an emptied group goes
        ArcadeChange removal;
        removal.remove = {acard + "/_Extra/Killer Instinct (v1.5d).mra", acard + "/_Extra/Bravo.mra", acard + "/_Extra/Delta.mra"};
        db.load();
        check(db.amendArcade(removal, &changed) && changed, "removing the games succeeds");
        list = db.pathsFor("Arcade");
        check(list.size() == 3, "Arcade.tsv is back to the official games");
        check(!fileExists(adir + "/Arcade-Manufacturer-Midway.tsv"), "the emptied manufacturer's list is deleted");
        makers = db.groupsFor(GameDatabase::kArcadeManufacturers);
        check(makers.size() == 2 && makers[0].count == 2 && makers[1].count == 1, "the catalogue lost it and the counts are back");
        cats = db.groupsFor(GameDatabase::kArcadeCategories);
        check(cats.size() == 1 && cats[0].name == "Fighter" && cats[0].count == 3, "the emptied category is gone as well");

        // a library with no Arcade at all gets the system on the first listing
        {
            const std::string ndir = dir + "-noarcade";
            std::system(("rm -rf '" + ndir + "'").c_str());
            GameDatabase nodb(ndir);
            nodb.setMountPoints(aroots);
            nodb.beginWrite(aroots);
            DatabaseSystem nes = makeSystem(acard, "NES", "NES", false);
            std::system(("mkdir -p '" + acard + "/games/NES'").c_str());
            nodb.writeSystem(nes, {acard + "/games/NES/Zelda.nes"});
            nodb.finishWrite();
            nodb.load();
            ArcadeChange first;
            first.add = {{acard + "/_Extra/Killer Instinct (v1.5d).mra", "Midway", "Fighter"}};
            check(nodb.amendArcade(first, &changed) && changed, "the first Arcade game of a library is listed");
            bool hasArcade = false;
            for (const DatabaseSystem &sys : nodb.systems()) if (sys.key == "Arcade" && sys.count == 1) hasArcade = true;
            check(hasArcade, "and the library has an Arcade system now");
        }
    }

    std::printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
