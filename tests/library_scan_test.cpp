#include "GameFolders.h"
// Host-side check of what LibraryScan makes of the game folders it finds, on scratch folders with
// empty dummy files: which folder of a disc-based system is one game, and which is only a place
// where somebody keeps many of them (a mounted share, a folder per region or per letter); which
// system a games folder belongs to when it is not named after the core (games/Genesis for the
// MegaDrive core), and which folder is read when a system has two.
//
// Build and run:  make -C tests

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <strings.h>
#include <unistd.h>
#include <vector>

#include "../src/device/Archive.h"
#include "../src/device/CoreAssociations.h"
#include "../src/device/DbGameDatabase.h"
#include "../src/device/DbImport.h"
#include "../src/device/RomId.h"
#include "../src/device/db/Cache.h"
#include "../src/device/db/Database.h"
#include "../src/device/GameDatabase.h"
#include "../src/device/Launcher.h"
#include "../src/device/GameLibrary.h"
#include "../src/device/LibraryScan.h"
#include "../src/device/SystemCatalog.h"

#include <utime.h>
#include <zlib.h>
#include <set>
#include <map>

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

// A zip of several files, not compressed: central directory with the real CRC32 and size of each, which is all that is read.
void pack(const std::string &path, const std::vector<std::pair<std::string, std::string>> &members) {
    std::string central;
    for (const auto &member : members) {
        central += std::string("PK\x01\x02", 4);
        for (int i = 0; i < 6; ++i) u16(central, 0);
        u32(central, unsigned(crc32(0, reinterpret_cast<const Bytef *>(member.second.data()), uInt(member.second.size()))));
        u32(central, unsigned(member.second.size()));
        u32(central, unsigned(member.second.size()));
        u16(central, unsigned(member.first.size()));
        for (int i = 0; i < 4; ++i) u16(central, 0);
        u32(central, 0);
        u32(central, 0);
        central += member.first;
    }
    std::string end("PK\x05\x06", 4);
    u16(end, 0); u16(end, 0); u16(end, unsigned(members.size())); u16(end, unsigned(members.size()));
    u32(end, unsigned(central.size()));
    u32(end, 0);
    u16(end, 0);
    touch(path);
    std::ofstream(path, std::ios::binary | std::ios::trunc) << central << end;
}

void put(const std::string &path, const std::string &content) {
    touch(path);
    std::ofstream(path, std::ios::binary | std::ios::trunc) << content;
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
Scanned scan(const std::string &root, const std::string &dir, const std::vector<std::string> &systemKeys = {}, size_t maxTitlesPerSystem = 0,
             unsigned depth = 1) {
    if (systemKeys.empty()) wipe("'" + dir + "' '" + dir + ".new' '" + dir + ".old'");
    LibraryScan run(dir);
    if (maxTitlesPerSystem) run.startJumpStart({root}, maxTitlesPerSystem, maxTitlesPerSystem);
    else run.start({root}, systemKeys, depth);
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

// Zips with many ROMs, and ids that come from what a ROM is (RomId.h).
namespace identity {

// The game of every file, as the database has it, by path below `card`.
std::map<std::string, std::string> games(db::Database &d, const std::string &card, bool roms = false) {
    std::map<std::string, std::string> out;
    for (const db::Identity &i : db::identities(d)) out[i.path.substr(card.size() + 1)] = roms ? i.romId : i.game;
    return out;
}

std::set<std::string> values(const std::map<std::string, std::string> &map) {
    std::set<std::string> out;
    for (const auto &entry : map) out.insert(entry.second);
    return out;
}

void tests(const std::string &base) {
    const std::string card = base + "/card", other = base + "/other", lists = base + "/a/gamesdb", lists2 = base + "/b/gamesdb";
    wipe("'" + base + "'");
    const std::string one(3000, '1'), two(3000, '2'), three(4000, '3'), four(5000, '4'), five(6000, '5');
    pack(card + "/games/Coleco/pack.zip", {{"set/Alpha (USA).col", one}, {"set/Alpha (Europe).col", two}, {"set/Beta.col", three},
                                           {"__MACOSX/set/._Beta.col", "junk"}, {"set/readme.txt", "hello"}});
    put(card + "/games/Coleco/Gamma.col", four);
    put(card + "/games/Coleco/Spare/Gamma again.col", four);
    pack(card + "/games/Coleco/Solo.zip", {{"Solo.col", five}, {"__MACOSX/._Solo.col", "junk"}});
    pack(card + "/games/C64/Quest.zip", {{"Quest (Disk 1).d64", one}, {"Quest (Disk 2).d64", two}});
    pack(card + "/games/C64/Both.zip", {{"One Game.d64", three}, {"Another.d64", four}});

    check(SystemCatalog::keyFor("Neogeo") == "NEOGEO" && SystemCatalog::displayName(SystemCatalog::keyFor("neogeo")) == "Neo Geo" &&
          SystemCatalog::keyFor("snes") == "snes" && SystemCatalog::keyFor("SNES") == "SNES", "id: a folder written otherwise is the same system");
    touch(base + "/a/.keep");
    touch(base + "/b/.keep");
    for (const std::string &root : {card, other}) {
        touch(root + "/_Console/ColecoVision_20260101.rbf");
        touch(root + "/_Computer/C64_20260101.rbf");
    }
    const Scanned s = scan(card, lists);
    check(s.count("Coleco") == 6 && s.has("Coleco", "games/Coleco/pack.zip/set/Beta.col") && s.has("Coleco", "games/Coleco/pack.zip/set/Alpha (USA).col"),
          "zip: each ROM of a zip is listed");
    check(s.has("Coleco", "games/Coleco/Solo.zip"), "zip: one ROM stays the zip, a Mac's leftovers are no ROM");
    check(s.has("C64", "games/C64/Quest.zip") && s.has("C64", "games/C64/Both.zip/Another.d64") && s.count("C64") == 3, "zip: the disks of one game stay one");
    check(romid::of(card + "/games/Coleco/pack.zip/set/Beta.col", {"col"}) == romid::of(card + "/games/Coleco/pack.zip/set/Beta.col", {}) &&
          !romid::of(card + "/games/Coleco/Solo.zip", {"col"}).empty(), "id: a ROM inside a zip has one");
    put(base + "/loose.col", three);
    check(romid::of(base + "/loose.col", {"col"}) == romid::of(card + "/games/Coleco/pack.zip/set/Beta.col", {"col"}), "id: loose or zipped, the same");

    db::Database *d = db::open(base + "/a/pats.db");
    check(d && dbimport::importGameList(*d, lists), "id: the scan goes into the database");
    if (!d) return;
    const std::map<std::string, std::string> before = games(*d, card), roms = games(*d, card, true);
    check(before.at("games/Coleco/pack.zip/set/Alpha (USA).col") == before.at("games/Coleco/pack.zip/set/Alpha (Europe).col") &&
          before.at("games/Coleco/pack.zip/set/Alpha (USA).col") != before.at("games/Coleco/pack.zip/set/Beta.col"), "id: two regions are one game");
    check(before.at("games/Coleco/Gamma.col") == before.at("games/Coleco/Spare/Gamma again.col"), "id: the same ROM twice is one game");

    // Another user: other names, other folders, one ROM loose instead of zipped. Then the same moves on the first card.
    pack(other + "/games/coleco/pal/A/renamed.zip", {{"x/Alpha (USA).col", one}, {"x/Alpha (Europe).col", two}});
    put(other + "/games/coleco/pal/beta/Beta.col", three);
    put(other + "/games/coleco/pal/G/Gamma.col", four);
    put(other + "/games/coleco/pal/S/Solo.col", five);
    scan(other, lists2, {}, 0, 3);
    db::Database *d2 = db::open(base + "/b/pats.db");
    check(d2 && dbimport::importGameList(*d2, lists2), "id: the other layout goes into its own database");
    if (!d2) return;
    std::set<std::string> mine = values(before);
    mine.erase(before.at("games/C64/Quest.zip"));
    mine.erase(before.at("games/C64/Both.zip/Another.d64"));
    mine.erase(before.at("games/C64/Both.zip/One Game.d64"));
    check(values(games(*d2, other)) == mine, "id: other folders and names give the same game ids");

    wipe("'" + card + "/games/Coleco'");
    pack(card + "/games/Coleco/pal/moved.zip", {{"Alpha (USA).col", one}, {"Alpha (Europe).col", two}, {"Beta.col", three}});
    put(card + "/games/Coleco/pal/G/Delta.col", four);
    put(card + "/games/Coleco/pal/S/Solo.col", five);
    scan(card, lists, {}, 0, 3);
    check(dbimport::importGameList(*d, lists), "id: rescan after moving and renaming");
    const std::map<std::string, std::string> after = games(*d, card);
    check(values(after) == values(before), "id: moved and renamed, every game keeps its id");
    check(after.count("games/Coleco/pal/G/Delta.col") && after.at("games/Coleco/pal/G/Delta.col") == before.at("games/Coleco/Gamma.col") &&
          games(*d, card, true).at("games/Coleco/pal/G/Delta.col") == roms.at("games/Coleco/Gamma.col"), "id: the renamed file is the same ROM and game");

    // A scan of some systems reads only their files: the others keep the ids they have. A scan of everything reads all of them.
    {
        const std::string some = base + "/some", work = base + "/e/work", store = base + "/e/pats.db";
        touch(base + "/e/.keep");
        touch(some + "/_Console/ColecoVision_20260101.rbf");
        touch(some + "/_Computer/C64_20260101.rbf");
        const std::string mine = "games/Coleco/Mine.col", theirs = "games/C64/Theirs.d64";
        put(some + "/" + mine, one);
        put(some + "/" + theirs, one);
        const auto run = [&](const std::vector<std::string> &keys) {
            LibraryScan scan(std::unique_ptr<GameDatabase>(new DbGameDatabase(store, work, false)));
            scan.start({some}, keys, 1);
            for (int guard = 0; scan.running() && guard < 100000; ++guard) scan.step();
            db::Database *saved = db::open(store);
            return scan.state() == LibraryScan::State::Done && saved ? games(*saved, some, true) : std::map<std::string, std::string>();
        };
        const auto first = run({});
        check(first.size() == 2 && first.count(mine) && !first.at(mine).empty() && first.at(mine) == first.at(theirs), "id: a scan of everything reads both systems");
        put(some + "/" + mine, three);
        put(some + "/" + theirs, three);
        const auto partial = run({"Coleco"});
        check(partial.size() == 2 && partial.at(mine) != first.at(mine) && partial.at(theirs) == first.at(theirs), "id: a scan of one system does not read the others");
        const auto full = run({});
        check(full.size() == 2 && full.at(theirs) == partial.at(mine), "id: the next scan of everything sees the change");
        DbGameDatabase list(store, work, false);
        put(some + "/" + theirs, four);
        put(some + "/games/Coleco/New.col", five);
        bool listed = false;
        check(list.load() && list.amendSystem("Coleco", some + "/games/Coleco/New.col", &listed) && listed, "id: a game is added to the list");
        const auto added = games(*db::open(store), some, true);
        check(added.size() == 3 && !added.at("games/Coleco/New.col").empty() && added.at(theirs) == full.at(theirs), "id: adding a game reads only that game");
    }

    // Two MSU-1 packs can hold the same ROM and different music: they are not taken for copies of one another.
    const std::string packs = base + "/msu", packLists = base + "/c/gamesdb";
    touch(base + "/c/.keep");
    touch(packs + "/_Console/SNES_20260101.rbf");
    put(packs + "/games/SNES/Alpha (MSU1).sfc", one);
    put(packs + "/games/SNES/Alpha 3 (MSU-1).sfc", one);
    scan(packs, packLists);
    db::Database *d3 = db::open(base + "/c/pats.db");
    check(d3 && dbimport::importGameList(*d3, packLists), "id: the MSU-1 packs go into the database");
    if (!d3) return;
    const std::map<std::string, std::string> twins = games(*d3, packs), twinRoms = games(*d3, packs, true);
    check(twins.size() == 2 && twinRoms.at("games/SNES/Alpha (MSU1).sfc") == twinRoms.at("games/SNES/Alpha 3 (MSU-1).sfc") &&
          twins.at("games/SNES/Alpha (MSU1).sfc") != twins.at("games/SNES/Alpha 3 (MSU-1).sfc"), "id: one ROM in two MSU-1 packs stays two entries");
    check(romid::interchangeable("3000-aa", "x/Alpha.sfc") && !romid::interchangeable("3000-aa", "x/Alpha (MSU1).zip"), "id: an MSU-1 pack is never a mere copy");
    check(db::hashTasks(*d3, 100).empty(), "id: a file with a ROM id is not read a second time");

    // A zip with the disks of one game, named the TOSEC way, stays one entry.
    const std::string amiga = base + "/amiga";
    touch(amiga + "/_Computer/Minimig_20260101.rbf");
    pack(amiga + "/games/Amiga/Alcatraz.zip", {{"Alcatraz (1992)(Infogrames)[cr BST](Disk 1 of 2)[t +7 ZNT].adf", one},
                                               {"Alcatraz (1992)(Infogrames)[cr BST](Disk 2 of 2).adf", two}});
    pack(amiga + "/games/Amiga/Aladdin.zip", {{"A/Aladdin (1994)(Virgin)(AGA)[cr PDY](Disk 1 of 2).adf", three},
                                              {"A/Aladdin (1994)(Virgin)(AGA)[cr PDY](Disk 2 of 2).adf", four}});
    touch(base + "/f/.keep");
    const Scanned disks = scan(amiga, base + "/f/gamesdb");
    check(disks.count("Amiga") == 2 && disks.has("Amiga", "games/Amiga/Alcatraz.zip") && disks.has("Amiga", "games/Amiga/Aladdin.zip"),
          "zip: the disks of a TOSEC set stay one");

    // With the database a scan works in memory; what it read of the files is kept in the cache database, for the next scan.
    const std::string kept = base + "/e";
    touch(kept + "/memory/.keep");   // /tmp on the device: the folder of the working directory is there
    db::cache::setFile(kept + "/cache.db");
    {
        LibraryScan run(std::unique_ptr<GameDatabase>(new DbGameDatabase(kept + "/pats.db", kept + "/memory/list", false)));
        run.start({packs}, {}, 1);
        for (int guard = 0; run.running() && guard < 100000; ++guard) run.step();
        if (run.state() != LibraryScan::State::Done) std::printf("scan: %s\n", run.error().c_str());
        check(run.state() == LibraryScan::State::Done && !db::cache::all("rom-id").empty() && access((kept + "/cache.db").c_str(), F_OK) == 0,
              "id: a scan keeps what it read, on the card too");
    }
    db::cache::setFile("");

    // A zip past 4 GB names its directory in zip64 records; the file here is mostly a hole.
    const std::string huge = base + "/huge.zip";
    {
        const auto u64 = [](std::string &s, unsigned long long v) { u32(s, unsigned(v & 0xffffffffu)); u32(s, unsigned(v >> 32)); };
        const unsigned long long at = 5ULL << 30;
        std::string central("PK\x01\x02", 4);
        for (int i = 0; i < 6; ++i) u16(central, 0);
        u32(central, unsigned(crc32(0, reinterpret_cast<const Bytef *>(three.data()), uInt(three.size()))));
        u32(central, unsigned(three.size())); u32(central, 0xffffffffu);
        u16(central, 7); u16(central, 12);
        for (int i = 0; i < 3; ++i) u16(central, 0);
        u32(central, 0); u32(central, 0);
        central += "Big.col";
        u16(central, 1); u16(central, 8); u64(central, three.size());
        std::string end("PK\x06\x06", 4);
        u64(end, 44); u16(end, 45); u16(end, 45); u32(end, 0); u32(end, 0); u64(end, 1); u64(end, 1); u64(end, central.size()); u64(end, at);
        end += std::string("PK\x06\x07", 4);
        u32(end, 0); u64(end, at + central.size()); u32(end, 1);
        end += std::string("PK\x05\x06", 4);
        u16(end, 0); u16(end, 0); u16(end, 0xffff); u16(end, 0xffff); u32(end, 0xffffffffu); u32(end, 0xffffffffu); u16(end, 0);
        std::ofstream out(huge, std::ios::binary | std::ios::trunc);
        out.seekp(std::streamoff(at));
        out << central << end;
    }
    const std::vector<ArchiveEntry> big4 = Archive::list(huge);
    check(big4.size() == 1 && big4[0].name == "Big.col" && big4[0].size == three.size() &&
          romid::of(huge, {"col"}) == romid::of(base + "/loose.col", {"col"}), "zip: one over 4 GB is read, with its zip64 records");
    unlink(huge.c_str());

    // Discs, large files and arcade sets have an id of their own.
    const std::string discs = base + "/discs";
    put(discs + "/Game/Game.cue", "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n");
    put(discs + "/Game/Game (Track 1).bin", std::string(3000, 't'));
    put(discs + "/Renamed/Other.cue", "FILE \"x.bin\" BINARY\n");
    put(discs + "/Renamed/x.bin", std::string(3000, 't'));
    check(!romid::of(discs + "/Game", {}).empty() && romid::of(discs + "/Game", {}) == romid::of(discs + "/Renamed", {}), "id: a disc folder is its first track");
    const std::string big = discs + "/big.neo", copy = discs + "/copy.neo";
    for (const std::string &file : {big, copy}) {
        put(file, "start");
        check(truncate(file.c_str(), romid::kLargestFile + 100) == 0, "id: a large file is made");
    }
    const std::string sampled = romid::of(big, {"neo"});
    check(sampled.size() > 1 && sampled[0] == 'p' && !romid::exact(sampled) && sampled == romid::of(copy, {"neo"}), "id: a large file is sampled, and not called the same for sure");
    std::fstream(copy, std::ios::in | std::ios::out | std::ios::binary).seekp(0).write("S", 1);
    check(romid::of(copy, {"neo"}) != sampled, "id: a change in a sampled block gives another id");
    put(discs + "/Set.mra", "<misterromdescription><rbf>core</rbf><setname>set</setname></misterromdescription>");
    put(discs + "/Renamed set.mra", "<misterromdescription><rbf>core</rbf><setname>set</setname><name>x</name></misterromdescription>");
    check(!romid::of(discs + "/Set.mra", {}).empty() && romid::of(discs + "/Set.mra", {}) == romid::of(discs + "/Renamed set.mra", {}), "id: an arcade game is its core and set name");
    std::string chd = "MComprHD" + std::string(116, '\0');
    chd[15] = 5; chd[39] = 100; chd[64] = 7;
    put(discs + "/a.chd", chd);
    put(discs + "/b.chd", chd + "other compression");
    check(romid::of(discs + "/a.chd", {}) == "h100-0700000000000000" && romid::of(discs + "/b.chd", {}) == romid::of(discs + "/a.chd", {}), "id: a CHD is the disc its header names");
    put(discs + "/whole.bin", std::string(2 * 1024 * 1024, 'w'));
    db::cache::setFile(discs + "/cache.db");
    romid::Cache cache;
    cache.of(discs + "/whole.bin", {});
    db::cache::Item saved;
    check(cache.save() && db::cache::get("rom-id", discs + "/whole.bin", saved) && saved.value.find('\t') != std::string::npos,
          "id: what was read is kept, with what sampling would give");
    db::cache::setFile("");
    wipe("'" + base + "'");
}

// Issue #12: a path that is used again for another file of the same size and time, and the scan after the library update.
void reused(const std::string &base) {
    const std::string card = base + "/card", nes = card + "/games/NES", castle = nes + "/Castle.nes", renamed = nes + "/Castle Renamed.nes", mega = nes + "/Mega.nes";
    wipe("'" + base + "'");
    touch(card + "/_Console/NES_20260101.rbf");
    put(castle, std::string(3000, 'c'));
    put(mega, std::string(3000, 'm'));
    const auto old = [](const std::string &file) {
        const struct utimbuf times = {1000000000, 1000000000};
        check(utime(file.c_str(), &times) == 0, "reuse: the time is set");
    };
    old(castle);
    old(mega);
    touch(base + "/memory/.keep");
    db::cache::setFile(base + "/cache.db");

    // The library update happens while the GUI runs: the scan made at its start must write where the game list is by then.
    bool updated = false;
    LibraryScan run([&] {
        return std::unique_ptr<GameDatabase>(updated ? static_cast<GameDatabase *>(new DbGameDatabase(base + "/pats.db", base + "/memory/list", false))
                                                     : new GameDatabase(base + "/flat"));
    });
    const auto scanAll = [&] {
        run.start({card}, {}, 1);
        for (int guard = 0; run.running() && guard < 100000; ++guard) run.step();
        if (run.state() != LibraryScan::State::Done) std::printf("scan: %s\n", run.error().c_str());
        return run.state() == LibraryScan::State::Done;
    };
    check(scanAll(), "reuse: scanned before the library update");
    updated = true;
    check(scanAll(), "reuse: scanned after it");
    db::Database *d = db::open(base + "/pats.db");
    check(d && games(*d, card).size() == 2, "reuse: the scan after the library update writes into the database");
    if (!d) return;
    const std::map<std::string, std::string> before = games(*d, card), roms = games(*d, card, true);
    db::writeList(*d, {"favorites", "favorites", "", "", {{"NES", castle, "Castle"}}});

    check(std::rename(castle.c_str(), renamed.c_str()) == 0, "reuse: renamed");
    put(castle, std::string(3000, 'm'));
    old(castle);
    check(scanAll(), "reuse: scanned again");
    const std::map<std::string, std::string> after = games(*d, card), romsAfter = games(*d, card, true);
    check(after.at("games/NES/Castle Renamed.nes") == before.at("games/NES/Castle.nes"), "reuse: the renamed file keeps its game");
    check(after.at("games/NES/Castle.nes") == before.at("games/NES/Mega.nes") && romsAfter.at("games/NES/Castle.nes") == roms.at("games/NES/Mega.nes"),
          "reuse: the file at the old path is what it holds");
    const std::vector<db::Entry> favorites = db::entries(*d, "favorites");
    check(favorites.size() == 1 && favorites[0].path == renamed, "reuse: the favorite follows the file, not the path");
    check(db::lostFiles(*d).empty(), "reuse: nothing is lost");

    // Replaced where it lies (an update), the old content nowhere: the entry stays.
    put(mega, std::string(3100, 'u'));
    check(scanAll(), "reuse: scanned after an update");
    check(games(*d, card).at("games/NES/Mega.nes") == after.at("games/NES/Mega.nes"), "reuse: a file replaced in place keeps its game");
    db::cache::setFile("");
}

}  // namespace identity

} // namespace

int main() {
    const std::string base = "/tmp/mister-gui-library-scan-test-" + std::to_string(getpid());
    const std::string dir = base + "-db";
    const std::string clean = "'" + base + "-share' '" + base + "-classic' '" + base + "-genesis' '" + base + "-megadrive' '" + base + "-both' '" + base + "-oldcore' '" + base + "-card' '" + base + "-drive' '" + base + "-amiga' '" + base + "-deep' '" + base + "-dos' '" + base + "-pc' '" + dir + "' '" + dir + ".new' '" + dir + ".old'";
    wipe(clean);

    // ---- DOS games are launchers: a .mgl in "_DOS Games" that names the ao486 core (the MiSTer DOS collections, https://0mhz.net).
    {
        const std::string card = base + "-dos";
        touch(card + "/_Computer/ao486_20260603.rbf");
        touch(card + "/games/AO486/boot0.rom");
        touch(card + "/games/AO486/drv/MFSLFN.INF");        // the long file name driver is no game
        touch(card + "/games/AO486/drv/MFSLFN.VXD");
        const std::string launcher = "<mistergamedescription>\n    <rbf>_computer/ao486</rbf>\n    <file delay=\"0\" type=\"s\" index=\"2\" path=\"media/tetris classic/tetris classic.vhd\"/>\n    <reset delay=\"1\"/>\n</mistergamedescription>\n";
        touch(card + "/_DOS Games/Tetris Classic.mgl");
        touch(card + "/_DOS Games/Not Dos.mgl");
        touch(card + "/_DOS Games/notes.txt");
        if (std::system(("printf '%s' '" + launcher + "' > '" + card + "/_DOS Games/Tetris Classic.mgl'").c_str()) != 0) check(false, "could not write the launcher");
        if (std::system(("printf '<mistergamedescription><rbf>_console/snes</rbf></mistergamedescription>' > '" + card + "/_DOS Games/Not Dos.mgl'").c_str()) != 0) check(false, "could not write the other launcher");

        const Scanned dos = scan(card, dir);
        check(dos.count("AO486") == 1 && dos.has("AO486", "_DOS Games/Tetris Classic.mgl"),
              "PC (486): the launcher in _DOS Games is the game; the drivers, a launcher of another core and a text file are not");
    }

    // ---- Search depth: a collection sorted into folders within folders (category, then letter range) needs more than the first level.
    {
        const std::string card = base + "-deep";
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/SNES/Top.sfc");
        touch(card + "/games/SNES/Action/One.sfc");
        touch(card + "/games/SNES/Action/A-K/Two.sfc");
        touch(card + "/games/SNES/Action/A-K/Zed/Three.sfc");
        touch(card + "/games/SNES/Action/A-K/Zed/Deeper/Four.sfc");

        const Scanned one = scan(card, dir);
        check(one.count("SNES") == 2 && one.has("SNES", "games/SNES/Top.sfc") && one.has("SNES", "games/SNES/Action/One.sfc"),
              "depth 1 (the default): the folder and the folders in it, as always");
        const Scanned three = scan(card, dir, {}, 0, 3);
        check(three.count("SNES") == 4 && three.has("SNES", "games/SNES/Action/A-K/Zed/Three.sfc") && !three.has("SNES", "games/SNES/Action/A-K/Zed/Deeper/Four.sfc"),
              "depth 3: three folder levels below the system's folder");
        const Scanned five = scan(card, dir, {}, 0, 5);
        check(five.count("SNES") == 5 && five.has("SNES", "games/SNES/Action/A-K/Zed/Deeper/Four.sfc"), "depth 5: the game five folders below is found");
        wipe("'" + card + "'");
    }

    // ---- PC (486): the games are the MGLs of the packs (0MHz DOS collection, Windows 3.1/95 sets), not the files in games/AO486.
    {
        const std::string card = base + "-pc";
        auto write = [](const std::string &path, const std::string &text) {
            touch(path);
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << text;
        };
        touch(card + "/_Computer/ao486_20260101.rbf");
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/SNES/Top.sfc");
        touch(card + "/games/AO486/boot0.rom");
        touch(card + "/games/AO486/drv/MFSLFN.VXD");
        touch(card + "/games/AO486/media/glider/glider.vhd");
        touch(card + "/games/AO486/media/blockout/blockout.vhd");
        write(card + "/_Win 3.1 Games/Glider.mgl",
              "<mistergamedescription>\n    <rbf>_computer/ao486</rbf>\n"
              "    <file delay=\"0\" type=\"s\" index=\"2\" path=\"media/glider/glider.vhd\"/>\n"
              "    <file delay=\"0\" type=\"s\" index=\"4\" path=\"media/glider/glider.chd\"/>\n    <reset delay=\"1\"/>\n</mistergamedescription>\n");
        write(card + "/_DOS Games/Blockout.mgl",
              "\n<mistergamedescription>\n    <rbf>_computer/ao486</rbf>\n"
              "    <file delay=\"0\" type=\"s\" index=\"2\" path=\"media/blockout/blockout.vhd\"/>\n    <reset delay=\"1\"/>\n</mistergamedescription>\n");
        write(card + "/_DOS Games/A-M/Alone in the Dark.mgl",
              "<mistergamedescription><rbf>_Computer/ao486</rbf><file delay=\"0\" type=\"s\" index=\"2\" path=\"media/aitd/aitd.vhd\"/></mistergamedescription>");
        write(card + "/_DOS Games/Just the core.mgl", "<mistergamedescription><rbf>_computer/ao486</rbf></mistergamedescription>");
        write(card + "/_Other/Some Console Game.mgl",
              "<mistergamedescription><rbf>_console/snes</rbf><file delay=\"1\" type=\"f\" index=\"1\" path=\"x.sfc\"/></mistergamedescription>");
        write(card + "/_Computer/ao486.mgl", "<mistergamedescription><rbf>_computer/ao486</rbf><file delay=\"0\" type=\"s\" index=\"2\" path=\"x.vhd\"/></mistergamedescription>");

        const Scanned s = scan(card, dir);
        check(s.done, "pc: the scan finishes");
        dump(s, "AO486");
        check(s.has("AO486", "_DOS Games/Blockout.mgl") && s.has("AO486", "_Win 3.1 Games/Glider.mgl"),
              "pc: the MGLs of the menu folders are the games");
        check(s.has("AO486", "_DOS Games/A-M/Alone in the Dark.mgl"), "pc: an MGL a folder level down is found");
        check(!s.has("AO486", "_DOS Games/Just the core.mgl"), "pc: an MGL that mounts nothing is a shortcut, not a game");
        check(!s.has("AO486", "_Other/Some Console Game.mgl"), "pc: an MGL of another core is not a PC game");
        check(!s.has("AO486", "_Computer/ao486.mgl"), "pc: the core folders are not read");
        check(s.count("AO486") == 3, "pc: nothing from games/AO486 itself (images, drivers, boot ROMs)");
        check(s.count("SNES") == 1, "pc: the other systems are read as always");

        GameLibrary library(dir);
        library.setCoreRoots({card});
        check(library.load(), "pc: the library loads");
        const GameSystem *pc = nullptr;
        for (const GameSystem &system : library.systems()) if (system.dbKey == "AO486") pc = &system;
        check(pc && pc->name == "PC (486)", "pc: the system is PC (486)");
        if (pc) {
            const Game game = GameLibrary::makeGame(*pc, card + "/_DOS Games/Blockout.mgl", ArtworkVariant::Full);
            check(game.name == "Blockout", "pc: the game is named after its MGL");
            check(!game.boxartCandidates.empty() && game.boxartCandidates.front().find(card + "/games/AO486/media/Blockout") == 0,
                  "pc: its cover is in the system's media folder, not beside the MGL");
            check(library.systemForPath(card + "/_Win 3.1 Games/Glider.mgl") == pc, "pc: a path in a menu folder maps back to PC (486)");
        }
        check(Launcher::isMglGame(card + "/_DOS Games/Blockout.mgl") && !Launcher::isMglGame(card + "/games/SNES/Top.sfc"),
              "pc: an MGL game is started as it is");
        wipe("'" + card + "'");
    }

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
        check(GameLibrary::nameFor(system, disc1) == "Final Fantasy VII (USA) (Disc 1)", "share: an image is named after its file");
        const auto organized = [&](const std::string &folder) {
            std::vector<Game> games;
            for (const char *name : {"Crash Bandicoot (USA).chd", "Final Fantasy VII (USA) (Disc 1).chd", "Final Fantasy VII (USA) (Disc 2).chd",
                                     "Final Fantasy VII (USA) (Disc 3).chd"}) {
                Game game;
                game.path = folder + name;
                game.name = GameLibrary::nameFor(system, game.path);
                games.push_back(game);
            }
            return GameLibrary::organizeGames(system, games);
        };
        const std::vector<Game> flat = organized(card + "/games/PSX/"), shared = organized(psx);
        bool same = flat.size() == shared.size();
        for (size_t i = 0; same && i < flat.size(); ++i) {
            same = flat[i].name == shared[i].name && flat[i].versions.size() == shared[i].versions.size();
            for (size_t v = 0; same && v < flat[i].versions.size(); ++v) same = flat[i].versions[v].label == shared[i].versions[v].label;
        }
        check(same && shared.size() == 2, "share: a set of discs is grouped as it is directly in games/PSX");

        // The first-use sample still stops at its limit inside such a folder.
        const Scanned sample = scan(card, dir, {}, 4);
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

    // ---- Game folders (Settings): a system in two folders, merged or not; a drive switched off; an added folder that is not mounted.
    {
        const std::string card = base + "-folders-card", share = base + "-folders-share";
        touch(card + "/_Console/SNES_20260101.sfc.rbf");
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/SNES/Alpha.sfc");
        touch(card + "/games/SNES/Bravo.sfc");
        touch(share + "/SNES/Charlie.sfc");

        gamefolders::Config folders;
        folders.custom = {share};
        gamefolders::set(folders);
        {
            const Scanned s = scan(card, dir);
            check(s.done && s.count("SNES") == 2, "folders: not merged, the folder with more games is the library");
        }
        folders.merge = true;
        gamefolders::set(folders);
        {
            const Scanned s = scan(card, dir);
            check(s.done && s.count("SNES") == 3, "folders: merged, the games of both folders are listed");
        }
        folders.off = {share};
        gamefolders::set(folders);
        check(scan(card, dir).count("SNES") == 2, "folders: a folder switched off is not read");
        folders.off.clear();
        gamefolders::set(folders);
        {
            const Scanned s = scan(card, dir);
            wipe("'" + share + "'");
            GameDatabase again(dir);
            again.setMountPoints({card});
            check(again.load() && again.pathsFor("SNES").size() == 3, "folders: a share that is gone keeps its games in the list");
            LibraryScan run(dir);
            run.start({card});
            for (int guard = 0; run.running() && guard < 1000; ++guard) run.step();
            check(run.state() == LibraryScan::State::Failed, "folders: and a new scan stops instead of dropping them");
        }
        {
            gamefolders::Config c;
            std::string path = card + "/";
            check(gamefolders::add(c, path) == gamefolders::AddResult::Ok && path == card, "folders: a typed folder is added without the slash");
            path = card;
            check(gamefolders::add(c, path) == gamefolders::AddResult::AlreadyThere, "folders: not twice");
            path = "/media/fat/games/nas";
            check(gamefolders::add(c, path) == gamefolders::AddResult::Covered, "folders: nothing a drive already reads");
            path = "relative";
            check(gamefolders::add(c, path) == gamefolders::AddResult::NotAbsolute, "folders: only a full path");
        }
        gamefolders::set(gamefolders::Config());
        wipe("'" + card + "' '" + share + "'");
    }

    // ---- games/Amiga with the core Minimig: the folder and the core have different names.
    {
        const std::string card = base + "-amiga";
        touch(card + "/_Computer/Minimig_20260101.rbf");
        touch(card + "/games/Amiga/Lemmings.adf");
        touch(card + "/games/Amiga/Sort/Turrican II.adf");
        const Scanned s = scan(card, dir);
        check(s.done && s.has("Amiga", "games/Amiga/Lemmings.adf"), "amiga: games/Amiga is found with the Minimig core");
        const DatabaseSystem *amiga = systemOf(s, "Amiga");
        check(amiga && amiga->core == "_Computer/Minimig", "amiga: and is started by that core");
    }

    // ---- DB9 builds (#7): hash and suffix behind the date, variants beside the core, and a CD folder of the cartridge core.
    {
        const std::string card = base + "-db9";
        touch(card + "/_Computer/MinimigUSERIO2_20261024_aaaaaaa_DB9.rbf");
        touch(card + "/_Computer/Minimig_20261024_bbbbbbb_DB9.rbf");
        touch(card + "/_Console/TurboGrafx16_20261024_963be1d_DB9.rbf");
        touch(card + "/games/Amiga/Lemmings.adf");
        touch(card + "/games/TGFX16/Bonk.pce");
        touch(card + "/games/TGFX16-CD/Godzilla (USA)/Godzilla (USA).chd");
        touch(card + "/games/TGFX16-CD/Lords of Thunder (USA)/Lords of Thunder (USA).chd");
        touch(card + "/games/TGFX16-CD/cd_bios.rom");
        const Scanned s = scan(card, dir);
        const DatabaseSystem *amiga = systemOf(s, "Amiga");
        check(amiga && amiga->core == "_Computer/Minimig", "db9: Minimig, not its USERIO2 variant");
        const DatabaseSystem *cd = systemOf(s, "TGFX16-CD");
        check(cd && cd->core == "_Console/TurboGrafx16", "db9: TurboGrafx-16 CD is found with the DB9 core");
        check(s.count("TGFX16-CD") == 2 && s.has("TGFX16-CD", "games/TGFX16-CD/Godzilla (USA)"), "db9: its games are listed, one per folder, without the BIOS");
        check(s.count("TGFX16") == 1, "db9: and the cartridge games beside it");
    }

    // ---- A known system without an installed core is listed, so the user can give it one; a folder nobody knows is not.
    {
        const std::string card = base + "-nocore";
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/SNES/Mario.sfc");
        touch(card + "/games/Saturn/Panzer Dragoon/Panzer Dragoon.cue");
        touch(card + "/games/Backups/readme.txt");
        const Scanned s = scan(card, dir);
        const DatabaseSystem *saturn = systemOf(s, "Saturn");
        check(saturn && saturn->core.empty(), "no core: a known system is listed, without a core");
        check(systemOf(s, "Backups") == nullptr, "no core: a folder of no known system is not");
        const DatabaseSystem *snes = systemOf(s, "SNES");
        check(snes && snes->core == "_Console/SNES", "no core: the others are as they were");
    }

    // ---- Settings -> Cores -> System to core association (#7): the table, the choices and a choice that takes effect.
    {
        const std::string card = base + "-assoc";
        touch(card + "/_Console/GBA_20261001_aaaaaaa.rbf");
        touch(card + "/_Console/GBA_20261024_512d970_DB9.rbf");
        touch(card + "/_Console/SNES_20260101.rbf");
        touch(card + "/games/GBA/Metroid.gba");
        touch(card + "/games/SNES/Mario.sfc");
        touch(card + "/games/Saturn/Panzer Dragoon/Panzer Dragoon.cue");   // a known system without a core
        const Scanned s = scan(card, dir);

        CoreAssociations associations(base + "-assoc-choices.txt");
        wipe("'" + base + "-assoc-choices.txt'");
        associations.load();
        GameLibrary library(dir);
        library.setCoreRoots({card});
        library.setCoreAssociations(&associations);
        check(s.done && library.load(), "association: the library loads");

        std::vector<GameLibrary::SystemCore> table = library.systemCores();
        auto rowOf = [&](const std::string &key) -> const GameLibrary::SystemCore * {
            for (const GameLibrary::SystemCore &row : table)
                if (row.key == key) return &row;
            return nullptr;
        };
        check(table.size() == 3 && strcasecmp(table[0].name.c_str(), table[1].name.c_str()) < 0 && strcasecmp(table[1].name.c_str(), table[2].name.c_str()) < 0, "association: the systems with games, sorted by name");
        check(rowOf("GBA") && rowOf("GBA")->core == "GBA" && rowOf("GBA")->version == "2026-10-01" && !rowOf("GBA")->chosen, "association: the automatic core of GBA is the plain one, with its date");
        check(rowOf("Saturn") && rowOf("Saturn")->core.empty() && rowOf("Saturn")->version.empty(), "association: a system without a core has no core and no version");

        std::vector<GameLibrary::CoreChoice> choices = library.coreChoices("GBA");
        check(choices.size() == 4 && choices[0].id.empty() && choices[0].current && choices[0].core == "GBA", "association: the choices start with Automatic, in use");
        check(choices[1].core == "GBA" && choices[2].core == "GBA (DB9)" && choices[3].core == "SNES", "association: then every core once, by name");

        check(library.chooseCore("GBA", "_Console/GBA (DB9)"), "association: a core is chosen");
        auto systemNamed = [&](const GameLibrary &l, const std::string &key) -> const GameSystem * {
            for (const GameSystem &g : l.systems())
                if (g.dbKey == key) return &g;
            return nullptr;
        };
        const GameSystem *gba = systemNamed(library, "GBA");
        check(gba && gba->core == "_Console/GBA_20261024_512d970_DB9", "association: the system now starts with that build");
        table = library.systemCores();
        check(rowOf("GBA") && rowOf("GBA")->core == "GBA (DB9)" && rowOf("GBA")->version == "2026-10-24" && rowOf("GBA")->chosen, "association: the table shows it");
        choices = library.coreChoices("GBA");
        check(!choices[0].current && choices[0].core == "GBA" && choices[2].current, "association: the choice list marks it, Automatic still names the automatic core");

        check(library.chooseCore("Saturn", "_Console/SNES"), "association: a system without a core is given one");
        const GameSystem *saturn = systemNamed(library, "Saturn");
        check(saturn && saturn->launchable() && saturn->core == "_Console/SNES", "association: and can be started");

        check(library.chooseCore("GBA", "") && systemNamed(library, "GBA") && systemNamed(library, "GBA")->core == "_Console/GBA_20261001_aaaaaaa", "association: Automatic goes back to the scan's core");
        GameLibrary again(dir);
        again.setCoreRoots({card});
        again.setCoreAssociations(&associations);
        again.load();
        check(systemNamed(again, "Saturn") && systemNamed(again, "Saturn")->core == "_Console/SNES", "association: a choice is still there after a restart");
    }

    // ---- A DB9 build of the core arrives after the scan (#7): the saved core name must not turn into "not associated".
    {
        const std::string card = base + "-late-db9";
        touch(card + "/_Console/NES_20260823.rbf");
        touch(card + "/_Console/SNES_20260823.rbf");
        touch(card + "/games/NES/Duck Hunt.nes");
        touch(card + "/games/snes/Mario.sfc");                              // the folder is lower case on this card
        const Scanned s = scan(card, dir);                                  // saves "_Console/NES": one NES core
        touch(card + "/_Console/NES_20261024_0e2e23e_DB9.rbf");              // now two

        const std::string choices = base + "-late-db9-choices.txt";
        wipe("'" + choices + "'");
        CoreAssociations associations(choices);
        associations.load();
        GameLibrary library(dir);
        library.setCoreRoots({card});
        library.setCoreAssociations(&associations);
        check(s.done && library.load(), "late db9: the library loads");
        auto systemNamed = [&](const GameLibrary &l, const std::string &key) -> const GameSystem * {
            for (const GameSystem &g : l.systems())
                if (g.dbKey == key) return &g;
            return nullptr;
        };
        touch(card + "/_Console/SNES_20261024_eb276a7_DB9.rbf");             // copied over while the GUI is running
        std::vector<GameLibrary::SystemCore> table = library.systemCores();
        auto rowOf = [&](const std::string &key) -> GameLibrary::SystemCore {
            for (const GameLibrary::SystemCore &row : table)
                if (row.key == key) return row;
            return GameLibrary::SystemCore();
        };
        check(rowOf("NES").core == "NES" && rowOf("NES").version == "2026-08-23" && !rowOf("NES").chosen, "late db9: the table shows the plain NES core, not \"not associated\"");
        check(systemNamed(library, "NES") && systemNamed(library, "NES")->core == "_Console/NES_20260823", "late db9: and the game starts with it, not with the newer file Main would take");
        check(rowOf("snes").core == "SNES" && rowOf("snes").version == "2026-08-23", "late db9: SNES, whose DB9 core came after the load, shows its plain core, with the folder in lower case");
        check(systemNamed(library, "snes") && systemNamed(library, "snes")->core == "_Console/SNES_20260823", "late db9: and starts with it");

        check(library.chooseCore("NES", "_Console/NES (DB9)"), "late db9: the DB9 core is chosen by hand");
        table = library.systemCores();
        check(rowOf("NES").core == "NES (DB9)" && rowOf("NES").version == "2026-10-24" && rowOf("NES").chosen, "late db9: the table shows it");
        check(systemNamed(library, "NES")->core == "_Console/NES_20261024_0e2e23e_DB9", "late db9: and the game starts with that file");
        check(library.chooseCore("NES", "") && systemNamed(library, "NES")->core == "_Console/NES_20260823", "late db9: Automatic is the plain core again");

        // Only the DB9 build installed: it is the one.
        wipe("'" + card + "/_Console/NES_20260823.rbf'");
        library.load();
        table = library.systemCores();
        check(rowOf("NES").core == "NES (DB9)" && !rowOf("NES").chosen, "late db9: with only the DB9 build, that is the core");
        check(systemNamed(library, "NES")->core == "_Console/NES", "late db9: named without a date, there is only one");
    }

    // ---- RetroAchievements (#7): the core that starts is the one the table shows, and a core chosen by hand is not swapped.
    {
        const std::string card = base + "-ra";
        touch(card + "/_Console/NES_20260823.rbf");
        touch(card + "/mister-pat/retroachievements/cores/NES.rbf");
        touch(card + "/games/NES/Zelda.nes");
        const Scanned s = scan(card, dir);

        const std::string choices = base + "-ra-choices.txt";
        wipe("'" + choices + "'");
        CoreAssociations associations(choices);
        associations.load();
        bool raOn = true;
        GameLibrary library(dir);
        library.setCoreRoots({card});
        library.setCoreAssociations(&associations);
        library.setAutomaticCoreHook([&](const std::string &core) {
            return raOn && core == "_Console/NES" ? std::string("mister-pat/retroachievements/cores/NES") : core;
        });
        check(s.done && library.load(), "ra: the library loads");
        auto nes = [&]() -> const GameSystem * {
            for (const GameSystem &g : library.systems())
                if (g.dbKey == "NES") return &g;
            return nullptr;
        };
        auto row = [&]() {
            for (const GameLibrary::SystemCore &r : library.systemCores())
                if (r.key == "NES") return r;
            return GameLibrary::SystemCore();
        };
        check(nes() && nes()->core == "mister-pat/retroachievements/cores/NES" && !nes()->coreChosen, "ra: automatic is the RetroAchievements core while it is on");
        check(row().core == "NES (RetroAchievements)" && !row().chosen, "ra: and the table says so, not that it was chosen");
        check(library.coreChoices("NES")[0].group == "RetroAchievements", "ra: Automatic says that it is the RetroAchievements core");

        check(library.chooseCore("NES", "_Console/NES"), "ra: the plain core is chosen by hand");
        check(nes()->core == "_Console/NES_20260823" || nes()->core == "_Console/NES", "ra: the system keeps it");
        check(nes()->coreChosen && row().core == "NES" && row().chosen, "ra: marked as chosen, so the launcher leaves it alone");

        check(library.chooseCore("NES", "mister-pat/retroachievements/cores/NES (RetroAchievements)"), "ra: the RetroAchievements core is chosen by hand");
        check(nes()->core == "mister-pat/retroachievements/cores/NES" && nes()->coreChosen, "ra: and starts");

        check(library.chooseCore("NES", ""), "ra: back to automatic");
        raOn = false;
        library.systemCores();
        check(library.coreChoices("NES")[0].group != "RetroAchievements", "ra: and it does not, with RetroAchievements off");
        check(nes()->core == "_Console/NES" && !nes()->coreChosen && row().core == "NES", "ra: with RetroAchievements off, automatic is the plain core");

        bool plainCoreChoice = false;
        for (const GameLibrary::CoreChoice &c : library.coreChoices("NES")) plainCoreChoice = plainCoreChoice || (c.group == "RetroAchievements" && c.core == "NES (RetroAchievements)");
        check(plainCoreChoice, "ra: the RetroAchievements core is offered in its own group");
    }

    // ---- The ROM slot of the core menu: NES is `FS,NESFDSNSF` (slot 0), SNES `FS1` (slot 1).
    {
        const std::string card = base + "-slots";
        touch(card + "/_Console/NES_20260823.rbf");
        touch(card + "/_Console/SNES_20260823.rbf");
        touch(card + "/_Console/ColecoVision_20260603.rbf");
        touch(card + "/games/Coleco/Donkey Kong.col");
        touch(card + "/games/NES/Zelda.nes");
        touch(card + "/games/SNES/Mario.sfc");
        const Scanned s = scan(card, dir);
        GameLibrary library(dir);
        library.setCoreRoots({card});
        check(s.done && library.load(), "slots: the library loads");
        const GameSystem *nes = nullptr, *snes = nullptr, *coleco = nullptr;
        for (const GameSystem &g : library.systems()) {
            if (g.dbKey == "Coleco") coleco = &g;
            if (g.dbKey == "NES") nes = &g;
            if (g.dbKey == "SNES") snes = &g;
        }
        check(nes && nes->fileIndex == 0 && nes->fileType == 'f', "slots: NES loads its ROM in slot 0");
        check(snes && snes->fileIndex == 1 && snes->fileType == 'f', "slots: SNES stays in slot 1");
        check(coleco && coleco->fileIndex == 0 && coleco->fileType == 'f', "slots: ColecoVision loads its cartridge in slot 0 (#13)");
    }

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

    // ---- The Commodore 64 core has two slots: disks are mounted (S0), cartridges and tapes are loaded (F1). Other systems keep theirs.
    {
        GameSystem c64;
        c64.name = "Commodore 64";
        c64.dbKey = "C64";
        c64.core = "_Computer/C64";
        int index = -1;
        char type = '?';
        Launcher::slotFor(c64, "/g/C64/Game.zip/Game.d64", index, type);
        check(index == 0 && type == 's', "c64: a .d64 is mounted in disk slot 0");
        Launcher::slotFor(c64, "/g/C64/Game.zip/Game.D81", index, type);
        check(index == 0 && type == 's', "c64: a .d81 (any case) is mounted in disk slot 0");
        Launcher::slotFor(c64, "/g/C64/Game.g64", index, type);
        check(index == 0 && type == 's', "c64: a .g64 is mounted");
        Launcher::slotFor(c64, "/g/C64/Game.t64", index, type);
        check(index == 0 && type == 's', "c64: a .t64 is mounted");
        Launcher::slotFor(c64, "/g/C64/Game.zip/Game.crt", index, type);
        check(index == 1 && type == 'f', "c64: a .crt goes to file slot 1");
        Launcher::slotFor(c64, "/g/C64/Game.tap", index, type);
        check(index == 1 && type == 'f', "c64: a .tap goes to file slot 1");
        check(Launcher::wantsAutoStart(c64, "/g/C64/Game (USA) (Disk 1).d64"), "c64: a disk is typed in automatically");
        check(!Launcher::wantsAutoStart(c64, "/g/C64/Game.crt"), "c64: a cartridge is not");
        check(!Launcher::wantsAutoStart(c64, "/g/C64/Game (USA) (Save Disk).d64"), "c64: a save disk is not");
        GameSystem gba;
        gba.name = "Game Boy Advance";
        gba.dbKey = "GBA";
        gba.fileIndex = 0;
        gba.core = "_Console/GBA";
        Launcher::slotFor(gba, "/g/GBA/Game.gba", index, type);
        check(index == 0 && type == 'f', "gba: the system's slot");
        gba.core = "_Console/GBA_accuracy_20261024_8d3c74d_DB9";
        Launcher::slotFor(gba, "/g/GBA/Game.gba", index, type);
        check(index == 1 && type == 'f', "gba: the accuracy core has its ROM in slot 1");
        GameSystem other;
        other.name = "SNES";
        other.dbKey = "SNES";
        check(!Launcher::wantsAutoStart(other, "/g/SNES/Game.d64"), "another system is not");
        const std::vector<std::string> keys = Launcher::autoStartKeys();
        check(keys.size() > 10 && keys.front().compare(0, 5, "wait:") == 0 && keys.back() == "enter", "the key sequence waits first and ends with Return");
        c64.dbKey.clear();
        Launcher::slotFor(c64, "/g/C64/Game.d64", index, type);
        check(index == 0 && type == 's', "c64: found by the core's name when there is no database key");
        GameSystem snes;
        snes.name = "SNES";
        snes.dbKey = "SNES";
        snes.core = "_Console/SNES";
        Launcher::slotFor(snes, "/g/SNES/Game.sfc", index, type);
        check(index == 1 && type == 'f', "other systems keep their own slot");
        snes.fileIndex = 0;
        snes.fileType = 's';
        Launcher::slotFor(snes, "/g/SNES/Game.d64", index, type);
        check(index == 0 && type == 's', "a system with its own slot is not changed by the extension");
    }

    identity::tests(base + "-identity");
    identity::reused(base + "-reused");
    wipe(clean);
    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
