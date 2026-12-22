// Host-side check of what LibraryScan makes of the game folders it finds, on scratch folders with
// empty dummy files: which folder of a disc-based system is one game, and which is only a place
// where somebody keeps many of them (a mounted share, a folder per region or per letter).
//
// Build and run:  make -C tests

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

#include "../src/device/GameDatabase.h"
#include "../src/device/Launcher.h"
#include "../src/device/Library.h"
#include "../src/device/LibraryScan.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

void touch(const std::string &path) {
    if (std::system(("mkdir -p \"$(dirname '" + path + "')\" && : > '" + path + "'").c_str()) != 0)
        std::printf("could not create %s\n", path.c_str());
}

void wipe(const std::string &paths) {
    if (std::system(("rm -rf " + paths).c_str()) != 0) std::printf("could not remove %s\n", paths.c_str());
}

// One scan of `root` into the database at `dir`, and what it saved.
struct Scanned {
    bool done = false;
    GameDatabase database;
    std::string root;

    explicit Scanned(const std::string &dir) : database(dir) {}

    // The saved list of one system, as paths below the root ("games/PSX/Alpha").
    std::vector<std::string> games(const std::string &key) const {
        std::vector<std::string> out;
        for (const std::string &path : database.pathsFor(key)) out.push_back(path.substr(root.size() + 1));
        return out;
    }
    bool has(const std::string &key, const std::string &relative) const {
        const std::vector<std::string> list = games(key);
        return std::find(list.begin(), list.end(), relative) != list.end();
    }
    size_t count(const std::string &key) const { return games(key).size(); }
};

Scanned scan(const std::string &root, const std::string &dir, size_t maxTitlesPerSystem = 0) {
    wipe("'" + dir + "' '" + dir + ".new' '" + dir + ".old'");
    LibraryScan run(dir);
    if (maxTitlesPerSystem) run.startJumpStart({root}, maxTitlesPerSystem, maxTitlesPerSystem);
    else run.start({root});
    for (int guard = 0; run.running() && guard < 100000; ++guard) run.step();

    Scanned out(dir);
    out.root = root;
    out.done = run.state() == LibraryScan::State::Done && out.database.load();
    if (!out.done) std::printf("scan: %s\n", run.error().c_str());
    return out;
}

void dump(const Scanned &scanned, const std::string &key) {
    for (const std::string &game : scanned.games(key)) std::printf("    %s: %s\n", key.c_str(), game.c_str());
}

} // namespace

int main() {
    const std::string base = "/tmp/mister-gui-library-scan-test-" + std::to_string(getpid());
    const std::string dir = base + "-db";
    const std::string clean = "'" + base + "-share' '" + base + "-classic' '" + dir + "' '" + dir + ".new' '" + dir + ".old'";
    wipe(clean);

    // ---- A share per system, mounted one level below the core's folder: games/PSX/NAS/*.chd.
    {
        const std::string card = base + "-share";
        for (const char *core : {"PSX", "Saturn", "MegaCD", "TurboGrafx16", "SNES"})
            touch(card + "/_Console/" + core + "_20260101.rbf");

        const std::string psx = card + "/games/PSX/NAS/";
        for (const char *disc : {"1", "2", "3"}) touch(psx + "Final Fantasy VII (USA) (Disc " + disc + ").chd");
        for (const char *title : {"Crash Bandicoot (USA)", "Gran Turismo (USA) (Rev 1)", "Metal Gear Solid (USA) (Disc 1) (Rev 1)",
                                  "Metal Gear Solid (USA) (Disc 2) (Rev 1)", "Ridge Racer (USA)", "Wipeout (USA)"})
            touch(psx + title + ".chd");
        touch(psx + "[BIOS] PlayStation (USA).chd");            // a BIOS dump is not a game, wherever it lies
        touch(psx + "media/Crash Bandicoot (USA).chd");         // never a game folder
        touch(psx + "readme.txt");
        // A game kept as a folder of tracks among the loose images, and one buried deeper than the scan goes.
        touch(psx + "Tekken 3 (USA)/Tekken 3 (USA).cue");
        touch(psx + "Tekken 3 (USA)/Tekken 3 (USA) (Track 1).bin");
        touch(psx + "Sorted/By Letter/Deep (USA).chd");

        for (const char *title : {"Nights into Dreams (USA)", "Panzer Dragoon (USA)", "Sega Rally Championship (USA)"})
            touch(card + "/games/Saturn/NAS/" + title + ".chd");
        for (const char *title : {"Lunar - The Silver Star (USA)", "Sonic CD (USA)"})
            touch(card + "/games/MegaCD/NAS/" + title + ".chd");
        for (const char *region : {"Europe", "Japan", "USA"}) touch(card + "/games/MegaCD/" + region + "/cd_bios.rom");
        for (const char *title : {"Castlevania - Rondo of Blood (Japan)", "Ys Book I & II (USA)"})
            touch(card + "/games/TGFX16-CD/NAS/" + title + ".chd");
        for (const char *title : {"Chrono Trigger (USA)", "Super Metroid (Japan, USA)"})
            touch(card + "/games/SNES/NAS/" + title + ".zip");

        const Scanned s = scan(card, dir);
        check(s.done, "share: the scan finishes");
        dump(s, "PSX");
        check(!s.has("PSX", "games/PSX/NAS"), "share: a folder of many disc games is not one game");
        check(s.has("PSX", "games/PSX/NAS/Crash Bandicoot (USA).chd") && s.has("PSX", "games/PSX/NAS/Wipeout (USA).chd"),
              "share: each disc image is its own entry");
        check(s.has("PSX", "games/PSX/NAS/Final Fantasy VII (USA) (Disc 1).chd") &&
              s.has("PSX", "games/PSX/NAS/Final Fantasy VII (USA) (Disc 2).chd") &&
              s.has("PSX", "games/PSX/NAS/Final Fantasy VII (USA) (Disc 3).chd"),
              "share: the discs of a set are listed like images directly in games/PSX");
        check(s.has("PSX", "games/PSX/NAS/Tekken 3 (USA)"), "share: a game folder among the loose images is a game");
        check(!s.has("PSX", "games/PSX/NAS/Tekken 3 (USA)/Tekken 3 (USA).cue"), "share: its cue sheet is not listed a second time");
        check(!s.has("PSX", "games/PSX/NAS/[BIOS] PlayStation (USA).chd"), "share: a BIOS dump is still skipped");
        check(!s.has("PSX", "games/PSX/NAS/media") && !s.has("PSX", "games/PSX/NAS/media/Crash Bandicoot (USA).chd"),
              "share: an ignored folder is still skipped");
        check(!s.has("PSX", "games/PSX/NAS/Sorted") && s.has("PSX", "games/PSX/NAS/Sorted/By Letter") &&
              !s.has("PSX", "games/PSX/NAS/Sorted/By Letter/Deep (USA).chd"),
              "share: sorting folders are followed (three levels), a game folder there is a game");
        check(s.count("PSX") == 11, "share: PlayStation has nine images and two game folders");
        check(s.count("Saturn") == 3 && s.has("Saturn", "games/Saturn/NAS/Panzer Dragoon (USA).chd"), "share: Saturn lists its three images");
        dump(s, "MegaCD");
        check(s.count("MegaCD") == 2 && s.has("MegaCD", "games/MegaCD/NAS/Sonic CD (USA).chd"), "share: Mega CD lists its two images");
        check(!s.has("MegaCD", "games/MegaCD/USA") && !s.has("MegaCD", "games/MegaCD/Europe") && !s.has("MegaCD", "games/MegaCD/Japan"),
              "share: the BIOS-only region folders stay hidden");
        check(s.count("TGFX16-CD") == 2 && s.has("TGFX16-CD", "games/TGFX16-CD/NAS/Ys Book I & II (USA).chd"),
              "share: TurboGrafx-16 CD lists its two images");
        check(s.count("SNES") == 2 && s.has("SNES", "games/SNES/NAS/Chrono Trigger (USA).zip"), "share: a cartridge system reads it as before");

        // Downstream, an image in the share is what an image directly in games/PSX is: a file that is started as it is, named after
        // itself, and grouped with the other discs of its set.
        GameSystem system;
        system.name = "PlayStation";
        system.dbKey = "PSX";
        system.discBased = true;
        const std::string disc1 = psx + "Final Fantasy VII (USA) (Disc 1).chd";
        // (A listed image is a file, which Launcher::resolveDisc() starts as it is; only a folder is looked into.)
        const std::vector<std::string> tekken = Launcher::discImages(psx + "Tekken 3 (USA)");
        check(tekken.size() == 1 && tekken.front() == psx + "Tekken 3 (USA)/Tekken 3 (USA).cue", "share: a listed game folder starts its cue sheet");
        check(Library::nameFor(system, disc1) == "Final Fantasy VII (USA) (Disc 1)", "share: an image is named after its file");
        const auto organized = [&](const std::string &folder) {
            std::vector<Game> games;
            for (const char *name : {"Crash Bandicoot (USA).chd", "Final Fantasy VII (USA) (Disc 1).chd", "Final Fantasy VII (USA) (Disc 2).chd",
                                     "Final Fantasy VII (USA) (Disc 3).chd"}) {
                Game game;
                game.path = folder + name;
                game.name = Library::nameFor(system, game.path);
                games.push_back(game);
            }
            return Library::organizeGames(system, games);
        };
        const std::vector<Game> flat = organized(card + "/games/PSX/"), shared = organized(psx);
        bool same = flat.size() == shared.size();
        for (size_t i = 0; same && i < flat.size(); ++i) {
            same = flat[i].name == shared[i].name && flat[i].versions.size() == shared[i].versions.size();
            for (size_t v = 0; same && v < flat[i].versions.size(); ++v) same = flat[i].versions[v].label == shared[i].versions[v].label;
        }
        check(same && shared.size() == 2, "share: a set of discs is grouped as it is directly in games/PSX");

        // The first-use sample still stops at its limit inside such a folder.
        const Scanned sample = scan(card, dir, 4);
        check(sample.done, "sample: the scan finishes");
        dump(sample, "PSX");
        check(sample.count("PSX") == 4, "sample: the title limit holds inside a folder of many games");
        check(!sample.has("PSX", "games/PSX/NAS"), "sample: and the folder itself is still not a game");
    }

    // ---- The layouts a disc game is kept in, each of them one game, and the folders that hold several of those.
    {
        const std::string card = base + "-classic";
        touch(card + "/_Console/PSX_20260101.rbf");
        touch(card + "/_Console/MegaCD_20260101.rbf");
        const std::string psx = card + "/games/PSX/";

        touch(psx + "Alpha/Alpha.cue");
        touch(psx + "Alpha/Alpha (Track 1).bin");
        touch(psx + "Alpha/Alpha (Track 2).bin");
        touch(psx + "Bravo/Bravo/Bravo.cue");
        touch(psx + "Bravo/Bravo/Bravo.bin");
        touch(psx + "Charlie/Disc1/Charlie.cue");
        touch(psx + "Charlie/Disc2/Charlie.cue");
        touch(psx + "Delta/Delta (USA) (Disc 1).chd");
        touch(psx + "Delta/Delta (USA) (Disc 2).chd");
        touch(psx + "Echo/disc1.cue");
        touch(psx + "Echo/disc2.cue");
        touch(psx + "Foxtrot/Foxtrot.cue");
        touch(psx + "Foxtrot/Foxtrot.chd");
        touch(psx + "India/CD1/India.cue");
        touch(psx + "India/CD 2/India.cue");
        touch(psx + "Juliet/Juliet (Europe) (Disc 1)/Juliet.cue");
        touch(psx + "Juliet/Juliet (Europe) (Disc 2)/Juliet.cue");
        touch(psx + "Kilo (USA).chd");
        touch(psx + "Lima/Lima [SLUS-00001].cue");
        touch(psx + "Lima/LIMA (v1.1).chd");
        // Folders that hold games rather than being one.
        touch(psx + "Shelf/Golf/Golf.cue");
        touch(psx + "Shelf/Golf/Golf.bin");
        touch(psx + "Shelf/Hotel/Hotel.chd");
        touch(psx + "Shelf/Empty/readme.txt");
        touch(psx + "Shelf/media/Golf/Golf.cue");
        touch(psx + "Mixed/Mike (USA).chd");
        touch(psx + "Mixed/November (USA).chd");
        touch(psx + "Mixed/Oscar/Oscar.cue");
        // Never games.
        touch(psx + "media/Poster.chd");
        touch(psx + "[BIOS] PlayStation (Japan).chd");
        touch(psx + "boot.rom");
        touch(psx + "Notes/readme.txt");

        touch(card + "/games/MegaCD/USA/cd_bios.rom");
        touch(card + "/games/MegaCD/Europe/cd_bios.rom");
        touch(card + "/games/MegaCD/Japan/cd_bios.rom");
        touch(card + "/games/MegaCD/Sonic CD/Sonic CD.cue");

        const Scanned s = scan(card, dir);
        check(s.done, "classic: the scan finishes");
        dump(s, "PSX");
        check(s.has("PSX", "games/PSX/Alpha"), "classic: Game/Game.cue with its tracks is one game");
        check(s.has("PSX", "games/PSX/Bravo/Bravo"), "classic: Game/Game/Game.cue is one game, the inner folder");
        check(s.has("PSX", "games/PSX/Charlie"), "classic: Game/Disc1 and Game/Disc2 are one game");
        check(s.has("PSX", "games/PSX/Delta"), "classic: a folder holding (Disc 1) and (Disc 2) is one game");
        check(s.has("PSX", "games/PSX/Echo"), "classic: a folder holding disc1.cue and disc2.cue is one game");
        check(s.has("PSX", "games/PSX/Foxtrot"), "classic: Game.cue beside Game.chd is one game");
        check(s.has("PSX", "games/PSX/India"), "classic: Game/CD1 and Game/CD 2 are one game");
        check(s.has("PSX", "games/PSX/Juliet"), "classic: disc folders that repeat the title are one game");
        check(s.has("PSX", "games/PSX/Kilo (USA).chd"), "classic: an image directly in the system folder is a game");
        check(s.has("PSX", "games/PSX/Lima"), "classic: tags and case do not make two titles");
        check(s.has("PSX", "games/PSX/Shelf/Golf") && s.has("PSX", "games/PSX/Shelf/Hotel"), "classic: a folder of game folders lists each of them");
        check(!s.has("PSX", "games/PSX/Shelf"), "classic: and is not a game itself");
        check(!s.has("PSX", "games/PSX/Shelf/Empty") && !s.has("PSX", "games/PSX/Shelf/media") && !s.has("PSX", "games/PSX/Shelf/media/Golf"),
              "classic: its empty and its ignored folders are not games");
        check(s.has("PSX", "games/PSX/Mixed/Mike (USA).chd") && s.has("PSX", "games/PSX/Mixed/November (USA).chd") &&
              s.has("PSX", "games/PSX/Mixed/Oscar") && !s.has("PSX", "games/PSX/Mixed"),
              "classic: loose images and game folders can share a folder");
        check(!s.has("PSX", "games/PSX/media") && !s.has("PSX", "games/PSX/media/Poster.chd") &&
              !s.has("PSX", "games/PSX/[BIOS] PlayStation (Japan).chd") && !s.has("PSX", "games/PSX/boot.rom") && !s.has("PSX", "games/PSX/Notes"),
              "classic: ignored folders, system files and empty folders are skipped");
        check(s.count("PSX") == 15, "classic: fifteen games, nothing else");
        dump(s, "MegaCD");
        check(s.count("MegaCD") == 1 && s.has("MegaCD", "games/MegaCD/Sonic CD"), "classic: BIOS-only region folders stay hidden");

        check(Launcher::discImages(psx + "Charlie").size() == 2, "classic: a game of disc folders still finds both discs");
        check(Launcher::discImages(psx + "Delta").size() == 2, "classic: a game of two images still finds both discs");
    }

    wipe(clean);
    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
