// Host-side check of what LibraryScan makes of the game folders it finds, on scratch folders with
// dummy files: which system a games folder belongs to when it is not named after the core
// (games/Genesis for the MegaDrive core), and which folder is read when a system has two.
//
// Build and run:  make -C tests

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "../src/device/Archive.h"
#include "../src/device/GameDatabase.h"
#include "../src/device/Library.h"
#include "../src/device/LibraryScan.h"
#include "../src/device/SystemCatalog.h"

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

void u16(std::string &b, unsigned v) { b += char(v & 0xFF); b += char((v >> 8) & 0xFF); }
void u32(std::string &b, unsigned v) { u16(b, v & 0xFFFF); u16(b, v >> 16); }

// A zip holding one file: central directory plus end record only, all Archive ever reads to name its files (see mra_file_test).
void zip(const std::string &path, const std::string &inner) {
    std::string central("PK\x01\x02", 4);
    for (int i = 0; i < 6; ++i) u16(central, 0);
    u32(central, 0);
    u32(central, 0);
    u32(central, 0);
    u16(central, unsigned(inner.size()));
    for (int i = 0; i < 4; ++i) u16(central, 0);
    u32(central, 0);
    u32(central, 0);
    central += inner;

    std::string end("PK\x05\x06", 4);
    u16(end, 0); u16(end, 0); u16(end, 1); u16(end, 1);
    u32(end, unsigned(central.size()));
    u32(end, 0);
    u16(end, 0);

    touch(path);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << central << end;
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

// `systemKeys` makes it a scan of those systems only, on top of the list the scan before it saved.
Scanned scan(const std::string &root, const std::string &dir, const std::vector<std::string> &systemKeys = {}) {
    if (systemKeys.empty()) wipe("'" + dir + "' '" + dir + ".new' '" + dir + ".old'");
    LibraryScan run(dir);
    run.start({root}, systemKeys);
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

// The saved record of a system, or null.
const DatabaseSystem *systemOf(const Scanned &scanned, const std::string &key) {
    for (const DatabaseSystem &system : scanned.database.systems())
        if (system.key == key) return &system;
    return nullptr;
}

// The file MiSTer is handed for a zipped game: found the way Library and Launcher do it, by the extensions of the system's key.
std::string romInside(const std::string &key, const std::string &zipPath) {
    std::vector<std::string> extensions;
    for (const std::string &ext : SystemCatalog::extensionsFor(key)) extensions.push_back("." + ext);
    return Archive::findRom(zipPath, extensions);
}

} // namespace

int main() {
    const std::string base = "/tmp/mister-gui-library-scan-test-" + std::to_string(getpid());
    const std::string dir = base + "-db";
    const std::string clean = "'" + base + "-genesis' '" + base + "-megadrive' '" + base + "-both' '" + base + "-oldcore' '" + base + "-card' '" + base +
                              "-drive' '" + dir + "' '" + dir + ".new' '" + dir + ".old'";
    wipe(clean);

    // ---- games/Genesis only, with the MegaDrive core: the folder MiSTer's older Genesis core used, kept by many libraries.
    {
        const std::string card = base + "-genesis";
        touch(card + "/_Console/MegaDrive_20260101.rbf");
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/SNES/Chrono Trigger (USA).sfc");
        zip(card + "/games/Genesis/NAS/Sonic The Hedgehog (USA, Europe).zip", "Sonic The Hedgehog (USA, Europe).md");
        zip(card + "/games/Genesis/NAS/Streets of Rage 2 (USA).zip", "Streets of Rage 2 (USA).md");
        touch(card + "/games/Genesis/Gunstar Heroes (USA).md");
        touch(card + "/games/Genesis/Joystick Test Program.md");   // a system file of the Mega Drive
        touch(card + "/games/Genesis/notes.txt");

        const Scanned s = scan(card, dir);
        check(s.done, "genesis: the scan finishes");
        const DatabaseSystem *md = systemOf(s, "MegaDrive");
        check(md != nullptr, "genesis: games/Genesis is the Mega Drive");
        check(systemOf(s, "Genesis") == nullptr, "genesis: and no system of its own");
        check(md && md->name == "Mega Drive" && md->core == "_Console/MegaDrive" && md->group == "Consoles", "genesis: named, started and grouped as the Mega Drive");
        check(md && md->dir == card + "/games/Genesis", "genesis: its folder is the one on the disk");
        dump(s, "MegaDrive");
        check(s.has("MegaDrive", "games/Genesis/NAS/Sonic The Hedgehog (USA, Europe).zip") && s.has("MegaDrive", "games/Genesis/NAS/Streets of Rage 2 (USA).zip") &&
              s.has("MegaDrive", "games/Genesis/Gunstar Heroes (USA).md"), "genesis: its games are listed where they are");
        check(!s.has("MegaDrive", "games/Genesis/Joystick Test Program.md") && !s.has("MegaDrive", "games/Genesis/notes.txt") && s.count("MegaDrive") == 3,
              "genesis: the Mega Drive's system files and other files are left out");
        check(md && romInside(md->key, card + "/games/Genesis/NAS/Sonic The Hedgehog (USA, Europe).zip") == "Sonic The Hedgehog (USA, Europe).md",
              "genesis: a zip resolves to the ROM inside it");

        // A scan of this system alone is asked for by its key, and reads the same folder again.
        zip(card + "/games/Genesis/NAS/Shinobi III (USA).zip", "Shinobi III (USA).md");
        const Scanned again = scan(card, dir, {"MegaDrive"});
        check(again.done && again.count("MegaDrive") == 4 && again.has("MegaDrive", "games/Genesis/NAS/Shinobi III (USA).zip"),
              "genesis: a scan of the Mega Drive alone reads games/Genesis");
        check(again.count("SNES") == 1, "genesis: and keeps the other systems");
    }

    // ---- games/Genesis with the older core that is itself called Genesis: that core starts the games.
    {
        const std::string card = base + "-oldcore";
        touch(card + "/_Console/Genesis_20200101.rbf");
        zip(card + "/games/Genesis/Sonic The Hedgehog (USA, Europe).zip", "Sonic The Hedgehog (USA, Europe).md");

        const Scanned s = scan(card, dir);
        const DatabaseSystem *md = systemOf(s, "MegaDrive");
        check(s.done && md && md->core == "_Console/Genesis" && s.count("MegaDrive") == 1, "old core: games/Genesis with a Genesis core uses that core");
        check(md && !romInside(md->key, card + "/games/Genesis/Sonic The Hedgehog (USA, Europe).zip").empty(), "old core: and its zips resolve too");
    }

    // ---- games/MegaDrive only: as it always was.
    {
        const std::string card = base + "-megadrive";
        touch(card + "/_Console/MegaDrive_20260101.rbf");
        zip(card + "/games/MegaDrive/Sonic The Hedgehog (USA, Europe).zip", "Sonic The Hedgehog (USA, Europe).md");
        touch(card + "/games/MegaDrive/Sorted/Gunstar Heroes (USA).md");

        const Scanned s = scan(card, dir);
        const DatabaseSystem *md = systemOf(s, "MegaDrive");
        check(s.done && md && md->name == "Mega Drive" && md->core == "_Console/MegaDrive" && md->dir == card + "/games/MegaDrive",
              "megadrive: games/MegaDrive is the Mega Drive, as before");
        check(s.count("MegaDrive") == 2 && s.has("MegaDrive", "games/MegaDrive/Sorted/Gunstar Heroes (USA).md"), "megadrive: its games are listed");
        check(romInside("MegaDrive", card + "/games/MegaDrive/Sonic The Hedgehog (USA, Europe).zip") == "Sonic The Hedgehog (USA, Europe).md",
              "megadrive: a zip resolves to the ROM inside it");
    }

    // ---- Both folders. One system, and the folder that holds the games is the one that is read, however many other files the
    // other one holds.
    {
        const std::string card = base + "-both";
        touch(card + "/_Console/MegaDrive_20260101.rbf");
        for (const char *file : {"boot.rom", "cheats.txt", "Joystick Test Program.md", "readme.txt"}) touch(card + "/games/MegaDrive/" + file);
        for (const char *title : {"Gunstar Heroes (USA)", "Sonic The Hedgehog (USA, Europe)", "Streets of Rage 2 (USA)"})
            zip(card + "/games/Genesis/NAS/" + title + ".zip", std::string(title) + ".md");

        const Scanned s = scan(card, dir);
        size_t megaDrives = 0;
        for (const DatabaseSystem &system : s.database.systems())
            if (system.name == "Mega Drive" || system.key == "Genesis" || system.key == "MegaDrive") ++megaDrives;
        check(s.done && megaDrives == 1 && systemOf(s, "MegaDrive") != nullptr, "both: games/Genesis and games/MegaDrive are one system");
        dump(s, "MegaDrive");
        check(s.count("MegaDrive") == 3 && s.has("MegaDrive", "games/Genesis/NAS/Gunstar Heroes (USA).zip"),
              "both: the folder with the games wins over the one with more files");
        check(systemOf(s, "MegaDrive") && systemOf(s, "MegaDrive")->dir == card + "/games/Genesis", "both: and is recorded as the system's folder");

        // The other way round: the games are in games/MegaDrive, a single stray one in games/Genesis.
        for (const char *title : {"Alien Soldier (Europe)", "Comix Zone (USA)", "Ristar (USA, Europe)", "Vectorman (USA, Europe)"})
            touch(card + "/games/MegaDrive/" + title + ".md");
        wipe("'" + card + "/games/Genesis/NAS/Gunstar Heroes (USA).zip' '" + card + "/games/Genesis/NAS/Streets of Rage 2 (USA).zip'");
        const Scanned other = scan(card, dir);
        check(other.done && other.count("MegaDrive") == 4 && other.has("MegaDrive", "games/MegaDrive/Comix Zone (USA).md") &&
              systemOf(other, "MegaDrive")->dir == card + "/games/MegaDrive", "both: with more games in games/MegaDrive, that folder is read");
    }

    // ---- The same choice for one system on two drives: a card whose folder holds one game and several other files, and a drive whose
    // folder holds the library, sorted into a folder.
    {
        const std::string card = base + "-card", drive = base + "-drive";
        touch(card + "/_Console/SNES_20260101.rbf");
        for (const char *file : {"Stray Game (USA).sfc", "cheats.txt", "notes.txt", "readme.txt"}) touch(card + "/games/SNES/" + file);
        for (const char *title : {"Chrono Trigger (USA)", "F-Zero (USA)", "Super Metroid (Japan, USA)"}) touch(drive + "/games/SNES/Sorted/" + title + ".sfc");

        wipe("'" + dir + "' '" + dir + ".new' '" + dir + ".old'");
        LibraryScan run(dir);
        run.start({card, drive});
        for (int guard = 0; run.running() && guard < 100000; ++guard) run.step();
        GameDatabase database(dir);
        const bool loaded = run.state() == LibraryScan::State::Done && database.load();
        const std::vector<std::string> games = loaded ? database.pathsFor("SNES") : std::vector<std::string>();
        check(loaded && games.size() == 3 && std::find(games.begin(), games.end(), drive + "/games/SNES/Sorted/F-Zero (USA).sfc") != games.end(),
              "two drives: the folder with more games is read, not the one with more files");
    }

    wipe(clean);
    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
