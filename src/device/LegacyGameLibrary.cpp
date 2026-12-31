#include "GameNames.h"
#include "MraFile.h"
#include "KeptFile.h"
#include "SettingsText.h"
#include "LegacyGameLibrary.h"
#include "GameFolders.h"

#include "CoreAssociations.h"
#include "CoreIndex.h"
#include "SystemCatalog.h"
#include "db/Cache.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace {

using gamenames::arcadeAlternativeTitle;
using gamenames::isDiscExtension;
using gamenames::isRegionFolderName;
using gamenames::lastComponent;
using gamenames::stripTrailingSlash;
using gamenames::trim;
using gamenames::versionKey;
using gamenames::versionTitle;

constexpr const char *kArcadeKey = "Arcade";
constexpr const char *kVersionCache = "version-groups";   // in the cache database
constexpr unsigned kVersionCacheFormat = 3;   // 2: an MSU-1 title is grouped with the game it is a short name of; 3: a folder of disks is one game, TOSEC names

uint64_t hashText(uint64_t hash, const std::string &text) {
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    hash ^= 0xff;
    return hash * 1099511628211ULL;
}

std::string versionCacheKey(const GameSystem &system) { return system.name + '\x1f' + system.dbKey; }

// What the entry was made from: the rules and the files listed.
std::string versionCacheStamp(uint64_t fingerprint) { return std::to_string(kVersionCacheFormat) + ":" + std::to_string(fingerprint); }

bool readVersionCache(const std::string &key, uint64_t fingerprint, std::vector<Game> &games) {
    db::cache::Item item;
    if (!db::cache::get(kVersionCache, key, item) || item.stamp != versionCacheStamp(fingerprint)) return false;
    std::istringstream in(item.value);
    size_t count = 0;
    if (!(in >> count) || count > 1000000) return false;
    std::vector<Game> loaded;
    loaded.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        Game game;
        size_t versions = 0;
        if (!(in >> std::quoted(game.path) >> std::quoted(game.name) >> versions) ||
            versions > 1000000) return false;
        game.versions.reserve(versions);
        for (size_t j = 0; j < versions; ++j) {
            Game::Variant version;
            if (!(in >> std::quoted(version.path) >> std::quoted(version.label))) return false;
            game.versions.push_back(std::move(version));
        }
        loaded.push_back(std::move(game));
    }
    games = std::move(loaded);
    return true;
}

void writeVersionCache(const std::string &key, uint64_t fingerprint, const std::vector<Game> &games) {
    std::ostringstream out;
    out << games.size() << '\n';
    for (const Game &game : games) {
        out << std::quoted(game.path) << ' ' << std::quoted(game.name) << ' '
            << game.versions.size() << '\n';
        for (const Game::Variant &version : game.versions)
            out << std::quoted(version.path) << ' ' << std::quoted(version.label) << '\n';
    }
    db::cache::put(kVersionCache, {key, versionCacheStamp(fingerprint), out.str()});
}

const char *kCoreDirs[] = {
    "/media/fat/_Console", "/media/fat/_Computer", "/media/fat/_Handheld",
    "/media/fat/_Arcade",  "/media/fat/_Other",    "/media/fat/_Utility",
    "/media/fat/_Ports",   "/media/fat/_ExtraCores",
};

// Which entry of the core's own OSD menu a game is handed to. The default, file slot 1, fits
// the cartridge cores; the ones below name a different slot in their Verilog CONF_STR, and
// sending a game to the wrong slot simply does nothing. Values read from each core's source:
//
//   PSX          "H7S1,CUECHD,Load CD"          MegaCD    "S0,CUECHD,Insert Disk"
//   Saturn       "S0,CUECHD,Insert Disc"        NeoGeo CD "S1,CUECHD,Load CD Image"
//   3DO          "S0,CUEISO,Insert Disk"        TGFX16    "FS0,PCEBIN,Load TurboGrafx"
//
// Slot defaults per system name; systems.conf overrides them.
struct SlotDefault {
    const char *system;
    int index;
    char type;   // 'f' file slot, 's' disk slot
};

// Matched case-insensitively against the display name below (kSlotDefaults was written in
// upper case for readability, GameSystem::name is not), so the exact case here does not
// matter — it just has to be the right word. "Mega CD", not "Sega CD", to match this
// project's own naming (see the alias table in SystemCatalog.cpp).
const SlotDefault kSlotDefaults[] = {
    {"PLAYSTATION", 1, 's'},
    {"SATURN", 0, 's'},
    {"MEGA CD", 0, 's'},
    {"TURBOGRAFX-16 CD", 0, 's'},
    {"NEO GEO CD", 1, 's'},
    {"3DO", 0, 's'},
    {"TURBOGRAFX-16", 0, 'f'},
    {"AMIGA", 0, 'f'},   // Minimig: the first floppy drive (DF0:); slot 1 put the disk into DF1: (found with #7)
    {"COLECOVISION", 0, 'f'},   // F,COLBINROM and F,SG: both lines have no number; Main takes the first for slot 0 (patches/0002; slot 1 matches no line)
    {"GAME BOY ADVANCE", 0, 'f'},   // FS,GBA without a number (stock and RetroAchievements core): slot 1 matches no line, the core stays on its start screen (#7)
    {"GAME BOY ADVANCE (2 PLAYER)", 0, 'f'},
    {"NES", 0, 'f'},   // FS,NESFDSNSF: no number after FS, so the ROM slot is 0 (slot 1 matches no entry and the game is never loaded)
};

// Preserve the existing artwork preference order without probing the drive here. The worker
// tests these paths in order and falls back to the original JPEG/PNG if a prepared file is
// absent.
std::vector<std::string> boxartCandidates(const std::string &base, ArtworkVariant variant) {
    std::vector<std::string> paths;
    if (variant != ArtworkVariant::Full) {
        const ArtworkBounds bounds = artworkBounds(variant);
        paths.push_back(base + bounds.suffix + ".bmp");
    }
    if (variant == ArtworkVariant::Home || variant == ArtworkVariant::Grid ||
        variant == ArtworkVariant::Small)
        paths.push_back(base + "-sm.jpg");
    paths.push_back(base + ".jpg");
    paths.push_back(base + ".png");
    return paths;
}

std::vector<std::string> backgroundCandidates(const std::string &base, bool preferSmall) {
    std::vector<std::string> paths;
    if (preferSmall) paths.push_back(base + "-sm.jpg");
    paths.push_back(base + ".jpg");
    paths.push_back(base + ".png");
    return paths;
}

// Uppercase letters and digits only, so "ATARI 2600", "Atari2600" and "atari-2600" match.
std::string normalise(const std::string &s) {
    std::string out;
    for (char c : s) {
        if (c >= 'a' && c <= 'z') out.push_back(char(c - 32));
        else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out.push_back(c);
    }
    return out;
}

// "SNES_20260823.rbf" -> "SNES";  "Atari 2600.mgl" -> "Atari 2600"
std::string coreNameOf(const std::string &filename) {
    const size_t dot = filename.find_last_of('.');
    std::string base = (dot == std::string::npos) ? filename : filename.substr(0, dot);

    const size_t underscore = base.find_last_of('_');
    if (underscore != std::string::npos && base.size() - underscore == 9) {
        bool allDigits = true;
        for (size_t i = underscore + 1; i < base.size(); ++i)
            if (base[i] < '0' || base[i] > '9') allDigits = false;
        if (allDigits) base = base.substr(0, underscore);
    }

    return base;
}

bool hasSuffix(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           strcasecmp(s.c_str() + s.size() - suffix.size(), suffix.c_str()) == 0;
}

// The order of the list; games of one name by their path, so the order does not depend on who built the list.
void sortByName(std::vector<Game> &games) {
    std::sort(games.begin(), games.end(), [](const Game &a, const Game &b) {
        const int order = strcasecmp(a.name.c_str(), b.name.c_str());
        return order ? order < 0 : a.path < b.path;
    });
}

} // namespace

bool Game::isArchive() const { return hasSuffix(path, ".zip"); }

std::vector<std::string> BaseGameLibrary::watchedPaths() {
    std::vector<std::string> paths(std::begin(kCoreDirs), std::end(kCoreDirs));
    paths.push_back(kOverridesFile);
    return paths;
}

void LegacyGameLibrary::indexCores() {
    for (const char *dir : kCoreDirs) {
        DIR *d = opendir(dir);
        if (!d) continue;

        while (dirent *entry = readdir(d)) {
            const std::string filename = entry->d_name;
            if (filename[0] == '.') continue;
            if (!hasSuffix(filename, ".rbf") && !hasSuffix(filename, ".mgl")) continue;

            CoreEntry core;
            core.key = normalise(coreNameOf(filename));
            core.relPath = std::string(lastComponent(dir)) + "/" + coreNameOf(filename);
            if (!core.key.empty()) cores_.push_back(core);
        }
        closedir(d);
    }
}

std::string LegacyGameLibrary::matchCore(const GameSystem &system) const {
    std::vector<std::string> keys;
    keys.push_back(normalise(system.name));
    for (const std::string &dir : system.romDirs) keys.push_back(normalise(lastComponent(dir)));

    for (const std::string &key : keys) {
        if (key.empty()) continue;
        for (const CoreEntry &core : cores_)
            if (core.key == key) return core.relPath;
    }

    // Fall back to a prefix match, which catches "GAMEBOYCOLOR" against "GBC"-style names.
    for (const std::string &key : keys) {
        if (key.size() < 3) continue;
        for (const CoreEntry &core : cores_)
            if (core.key.compare(0, key.size(), key) == 0 || key.compare(0, core.key.size(), core.key) == 0)
                return core.relPath;
    }

    return std::string();
}

void LegacyGameLibrary::applySlotDefaults() {
    for (GameSystem &system : systems_) {
        for (const SlotDefault &slot : kSlotDefaults) {
            if (strcasecmp(system.name.c_str(), slot.system) != 0) continue;
            system.fileIndex = slot.index;
            system.fileType = slot.type;
            break;
        }
    }
}

void LegacyGameLibrary::applyOverrides() {
    std::stringstream in;
    std::string kept, line, name;
    bool exists = false;
    if (keptfile::read(kOverridesFile, exists, kept)) in << kept;
    else {
        std::ifstream file(kOverridesFile);
        if (!file) return;
        in << file.rdbuf();
    }

    int index = 0;
    char type = 'f';
    while (std::getline(in, line)) {
        if (!settingstext::slotLine(line, name, index, type)) continue;
        for (GameSystem &system : systems_) {
            if (strcasecmp(system.name.c_str(), name.c_str()) != 0) continue;
            system.fileIndex = index;
            system.fileType = type;
        }
    }
}

bool LegacyGameLibrary::loadFromDatabase() {
    if (!database_->exists() || !database_->load()) return false;
    dbHasGames_.clear();

    for (const DatabaseSystem &entry : database_->systems()) {
        GameSystem system;
        system.name = entry.name;
        system.group = entry.group;
        system.core = entry.core;
        system.scannedCore = entry.core;
        system.dbKey = entry.key;
        system.discBased = entry.discBased;
        system.isArcade = entry.key == kArcadeKey;
        // Empty when the root this system lives on did not resolve (see GameDatabase::load)
        // — pushing it anyway would give resolveArtwork's fallback an empty prefix, which
        // matches every path there is, not none.
        if (!entry.dir.empty()) {
            system.romDirs.push_back(entry.dir);
            system.mediaDirs.push_back(entry.dir + "/media");
            for (const std::string &dir : gamefolders::otherSystemDirs(entry.dir, GameDatabase::mountPoints(), &SystemCatalog::keyFor)) {
                system.romDirs.push_back(dir);
                system.mediaDirs.push_back(dir + "/media");
            }
            if (!gamefolders::current().custom.empty()) system.mediaDirs.push_back(gamefolders::cardMediaDir(entry.key));
            // PC (486): its games are MGLs in the menu folders ("_DOS Games"); those folders belong to it too, so a favourite or
            // history entry there maps back to it. Its own folder stays first: covers go to its media folder (resolveArtwork).
            if (SystemCatalog::takesMglGames(entry.key))
                for (const std::string &folder : SystemCatalog::mglGameFolders(database_->roots()))
                    system.romDirs.push_back(folder);
        }

        // Needed to look inside a zip: MiSTer addresses an archived ROM as
        // "<archive>.zip/<inner file>", and finding that file means knowing which extension
        // to look for. Without this every archived game refuses to start — which is most of
        // a cartridge library.
        for (const std::string &ext : SystemCatalog::extensionsFor(entry.key))
            system.romExts.push_back("." + ext);

        if (system.isArcade) {
            system.romExts.push_back(".mra");
            // One system's .mra files can sit on several volumes at once; systemForPath()
            // needs every one of them to map a favourite or history entry back here, not
            // only the volume the catalogue happened to record as its directory.
            for (const std::string &root : database_->roots()) {
                if (root.empty()) continue;
                for (const std::string &folder : MraFile::arcadeFolders()) {
                    const std::string dir = root + "/" + folder;
                    if (std::find(system.romDirs.begin(), system.romDirs.end(), dir) ==
                        system.romDirs.end()) {
                        system.romDirs.push_back(dir);
                        system.mediaDirs.push_back(dir + "/media");
                    }
                }
            }
        }
        systems_.push_back(system);
    }

    return !systems_.empty();
}

bool LegacyGameLibrary::load() {
    systems_.clear();
    cores_.clear();
    gamesCache_.clear();
    usingDatabase_ = false;

    // Our own database is the only source of systems and games. Without one (a fresh card, before the game list was
    // built) the library is empty.
    if (!loadFromDatabase()) return false;

    usingDatabase_ = true;
    indexCores();
    applySlotDefaults();
    applyOverrides();
    applyCoreAssociations();
    return true;
}

namespace {
// "20261024" -> "2026-10-24"; anything else is shown as it is (empty stays empty).
std::string niceDate(const std::string &date) {
    if (date.size() != 8) return date;
    return date.substr(0, 4) + "-" + date.substr(4, 2) + "-" + date.substr(6, 2);
}

const CoreIndex::Build *buildOfPath(const std::vector<CoreIndex::Build> &builds, const std::string &path) {
    if (path.empty()) return nullptr;
    for (const CoreIndex::Build &build : builds)
        if (build.path == path) return &build;
    return nullptr;
}

// The core a system plays with when nobody chose one: what its scan found, looked at again against the cores installed now. The scan saved
// "_Console/NES" when there was one NES core; with a DB9 build beside it that name no longer says which one is meant (Main would take the
// newer file by name), so it is read again the way a scan would: the plain core before its variants, then the newest.
std::string automaticCore(const std::vector<CoreIndex::Build> &builds, const std::string &scanned) {
    if (scanned.empty() || buildOfPath(builds, scanned)) return scanned;
    const size_t slash = scanned.find('/');
    if (slash == std::string::npos) return scanned;
    const std::string dir = scanned.substr(0, slash), name = scanned.substr(slash + 1);
    const CoreIndex::Build *best = nullptr;
    for (const CoreIndex::Build &build : builds) {   // sorted by label, so the plain core of a name comes before its variants
        if (build.name != name || build.path.compare(0, dir.size() + 1, dir + "/") != 0) continue;
        if (!best || (!best->variant.empty() && build.variant.empty())) best = &build;
    }
    return best ? best->path : scanned;
}
}  // namespace

CoreIndex LegacyGameLibrary::scanCores() const {
    CoreIndex cores;
    cores.scan(coreRoots_.empty() ? MraFile::mountedRoots() : coreRoots_);
    return cores;
}

// What a system plays with when nobody chose: the core its scan found, read again against the installed ones, and then what the host
// puts in its place (the RetroAchievements core while RetroAchievements is on).
std::string LegacyGameLibrary::automaticFor(const std::vector<CoreIndex::Build> &builds, const std::string &scanned) const {
    std::string automatic = automaticCore(builds, scanned);
    if (!automaticHook_ || automatic.empty()) return automatic;
    std::string probe = automatic;   // the hook knows cores by their plain name
    if (const CoreIndex::Build *build = buildOfPath(builds, automatic)) probe = automatic.substr(0, automatic.find_last_of('/') + 1) + build->name;
    const std::string swapped = automaticHook_(probe);
    return swapped.empty() || swapped == probe ? automatic : swapped;
}

void LegacyGameLibrary::applyCoreAssociations() {
    CoreIndex cores = scanCores();
    const std::vector<CoreIndex::Build> builds = cores.builds();
    for (GameSystem &system : systems_) {
        if (system.isArcade || system.dbKey.empty()) continue;
        const std::string automatic = automaticFor(builds, system.scannedCore);
        system.core = associations_ ? associations_->coreFor(system.dbKey, automatic, cores, builds) : automatic;
        system.coreChosen = associations_ && !associations_->chosen(system.dbKey).empty() && cores.buildById(builds, associations_->chosen(system.dbKey));
    }
}


std::vector<LegacyGameLibrary::SystemCore> LegacyGameLibrary::systemCores() {
    applyCoreAssociations();   // the cores installed now, not those of the last load
    CoreIndex cores = scanCores();
    const std::vector<CoreIndex::Build> builds = cores.builds();

    std::vector<SystemCore> out;
    for (const GameSystem &system : systems_) {
        if (system.isArcade || system.dbKey.empty() || !hasGames(system)) continue;
        SystemCore row;
        row.key = system.dbKey;
        row.name = system.name;
        if (const CoreIndex::Build *build = buildOfPath(builds, system.core)) {
            row.core = build->label;
            row.version = niceDate(build->date);
        }
        row.chosen = system.coreChosen;
        out.push_back(row);
    }
    std::sort(out.begin(), out.end(), [](const SystemCore &a, const SystemCore &b) {
        const int c = strcasecmp(a.name.c_str(), b.name.c_str());
        return c != 0 ? c < 0 : a.key < b.key;
    });
    return out;
}

std::vector<LegacyGameLibrary::CoreChoice> LegacyGameLibrary::coreChoices(const std::string &systemKey) {
    applyCoreAssociations();
    CoreIndex cores = scanCores();
    const std::vector<CoreIndex::Build> builds = cores.builds();

    const GameSystem *system = nullptr;
    for (const GameSystem &candidate : systems_)
        if (!candidate.isArcade && CoreIndex::normalise(candidate.dbKey) == CoreIndex::normalise(systemKey)) system = &candidate;

    const std::string chosenId = associations_ ? associations_->chosen(systemKey) : std::string();
    const bool chosenInstalled = !chosenId.empty() && cores.buildById(builds, chosenId);

    std::vector<CoreChoice> out;
    CoreChoice automatic;
    if (system)
        if (const CoreIndex::Build *build = buildOfPath(builds, automaticFor(builds, system->scannedCore))) {
            automatic.core = build->label;
            automatic.version = niceDate(build->date);
            automatic.group = build->group;   // "RetroAchievements" when that core is what Automatic starts
        }
    automatic.current = !chosenInstalled;
    out.push_back(automatic);

    for (const CoreIndex::Build &build : builds) {
        if (build.group == "Arcade" || build.group == "Utility") continue;   // arcade games bring their own cores; utilities play no games
        CoreChoice choice;
        choice.id = build.id;
        choice.core = build.label;
        choice.version = niceDate(build.date);
        choice.group = build.group;
        choice.current = chosenInstalled && build.id == chosenId;
        out.push_back(choice);
    }
    return out;
}

bool LegacyGameLibrary::chooseCore(const std::string &systemKey, const std::string &choiceId) {
    if (!associations_ || !associations_->choose(systemKey, choiceId)) return false;
    applyCoreAssociations();
    return true;
}

std::string BaseGameLibrary::nameFor(const GameSystem &system, const std::string &path) {
    return gamenames::nameFor(path, system.discBased, system.romDirs);
}

bool BaseGameLibrary::isSystemFile(const GameSystem &system, const std::string &path) {
    return SystemCatalog::isSystemFile(system.dbKey.empty() ? system.name : system.dbKey, path);
}

Game BaseGameLibrary::makeStub(const GameSystem &system, const std::string &path) {
    Game game;
    game.path = path;
    game.name = nameFor(system, path);
    return game;
}

Game BaseGameLibrary::makeGame(const GameSystem &system, const std::string &path,
                       ArtworkVariant variant) {
    Game game = makeStub(system, path);
    resolveArtwork(system, game, variant);
    return game;
}

void BaseGameLibrary::resolveArtwork(const GameSystem &system, Game &game, ArtworkVariant variant) {
    const std::string &path = game.path;
    game.boxartCandidates.clear();
    game.backgroundCandidates.clear();
    game.boxart.clear();
    game.background.clear();
    game.boxartFallback.clear();
    game.backgroundFallback.clear();

    // Artwork sits next to the game itself. Deriving it from the game's own directory keeps
    // it right no matter which volume the game came from — a system's directories can span
    // the SD card and a USB drive at the same time.
    const size_t slash = path.find_last_of('/');
    // A PC (486) game is an MGL in a menu folder ("_DOS Games"): its covers sit in the system's own media folder
    // (games/AO486/media), not in a media folder beside the MGL, where the MiSTer menu would list it.
    const bool mglGame = hasSuffix(path, ".mgl") && !system.romDirs.empty();
    if (slash != std::string::npos) {
        const std::string media = (mglGame ? system.romDirs.front() : path.substr(0, slash)) + "/media/" + game.name;
        game.boxartCandidates = boxartCandidates(media, variant);
        game.backgroundCandidates = backgroundCandidates(
            media + "-BG", variant != ArtworkVariant::Full && variant != ArtworkVariant::Detail);
        game.boxart = game.boxartCandidates.front();
        game.background = game.backgroundCandidates.front();
    }

    // Games organised into subfolders keep their artwork one level up, in the system's own
    // media folder, because that is where a scraper puts it.
    for (const std::string &dir : system.romDirs) {
        if (mglGame) break;
        if (path.compare(0, dir.size(), dir) != 0) continue;
        const std::string media = dir + "/media/" + game.name;
        if (dir + "/media/" == path.substr(0, slash) + "/media/") break;   // already looking there
        const std::vector<std::string> boxFallbacks = boxartCandidates(media, variant);
        const std::vector<std::string> backgroundFallbacks = backgroundCandidates(
            media + "-BG", variant != ArtworkVariant::Full && variant != ArtworkVariant::Detail);
        game.boxartFallback = boxFallbacks.front();
        game.backgroundFallback = backgroundFallbacks.front();
        game.boxartCandidates.insert(game.boxartCandidates.end(), boxFallbacks.begin(),
                                     boxFallbacks.end());
        game.backgroundCandidates.insert(game.backgroundCandidates.end(),
                                         backgroundFallbacks.begin(), backgroundFallbacks.end());
        break;
    }

    // A game in an added folder (Game folders): its pictures are written to the SD card, and those come first; pictures lying next to the
    // game are still shown.
    if (gamefolders::isInAddedFolder(path)) {
        const std::string media = gamefolders::cardMediaDir(system.dbKey) + "/" + game.name;
        const std::vector<std::string> box = boxartCandidates(media, variant);
        const std::vector<std::string> background = backgroundCandidates(
            media + "-BG", variant != ArtworkVariant::Full && variant != ArtworkVariant::Detail);
        game.boxartFallback = game.boxart;
        game.backgroundFallback = game.background;
        game.boxart = box.front();
        game.background = background.front();
        game.boxartCandidates.insert(game.boxartCandidates.begin(), box.begin(), box.end());
        game.backgroundCandidates.insert(game.backgroundCandidates.begin(), background.begin(), background.end());
    }

    // A grouped game's display name no longer contains its region/revision suffix, while
    // existing artwork remains named after the representative ROM. Ask only for that ROM's
    // original name; the other paths in `versions` are launch choices, not extra artwork
    // candidates. This also keeps a coverless group from probing every ROM version.
    if (game.name != nameFor(system, path)) {
        Game original = makeStub(system, path);
        resolveArtwork(system, original, variant);
        for (const std::string &candidate : original.boxartCandidates)
            if (std::find(game.boxartCandidates.begin(), game.boxartCandidates.end(), candidate) ==
                game.boxartCandidates.end())
                game.boxartCandidates.push_back(candidate);
        for (const std::string &candidate : original.backgroundCandidates)
            if (std::find(game.backgroundCandidates.begin(), game.backgroundCandidates.end(), candidate) ==
                game.backgroundCandidates.end())
                game.backgroundCandidates.push_back(candidate);
    }
}

bool LegacyGameLibrary::hasGames(const GameSystem &system) const {
    if (!system.dbKey.empty()) {
        // The database lists only systems with files, but a core can leave its own boot ROM or database file in
        // its games folder (VideoBrain: boot.rom): such a system has no games. Only small lists can be that, so
        // only those are looked into, once.
        size_t recorded = 0;
        for (const DatabaseSystem &entry : database_->systems())
            if (entry.key == system.dbKey) { recorded = entry.count; break; }
        if (recorded == 0 || recorded > 8) return true;
        const auto known = dbHasGames_.find(system.dbKey);
        if (known != dbHasGames_.end()) return known->second;
        bool any = false;
        for (const std::string &path : database_->shownPathsFor(system.dbKey))
            if (!isSystemFile(system, path)) { any = true; break; }
        dbHasGames_[system.dbKey] = any;
        return any;
    }
    if (!scanningAllowed_) return false;

    for (const std::string &dir : system.romDirs) {
        DIR *d = opendir(dir.c_str());
        if (!d) continue;

        while (dirent *entry = readdir(d)) {
            const std::string filename = entry->d_name;
            if (filename[0] == '.') continue;

            bool match = hasSuffix(filename, ".zip");
            for (const std::string &ext : system.romExts)
                if (hasSuffix(filename, ext)) match = true;

            if (match && !isSystemFile(system, filename)) { closedir(d); return true; }
        }
        closedir(d);
    }
    return false;
}

const GameSystem *LegacyGameLibrary::findSystem(const std::string &name) const {
    for (const GameSystem &system : systems_)
        if (system.name == name) return &system;
    return nullptr;
}

const GameSystem *LegacyGameLibrary::arcadeSystem() const {
    for (const GameSystem &system : systems_)
        if (system.isArcade) return &system;
    return nullptr;
}

const GameSystem *LegacyGameLibrary::systemForPath(const std::string &path) const {
    const GameSystem *best = nullptr;
    size_t bestLength = 0;

    for (const GameSystem &system : systems_) {
        for (const std::string &dir : system.romDirs) {
            if (path.compare(0, dir.size(), dir) != 0) continue;
            if (dir.size() > bestLength) { best = &system; bestLength = dir.size(); }
        }
    }

    return best;
}

std::vector<std::string> LegacyGameLibrary::pathsOf(const GameSystem &system) const {
    if (!system.dbKey.empty()) {
        std::vector<std::string> paths = database_->shownPathsFor(system.dbKey);
        paths.erase(std::remove_if(paths.begin(), paths.end(), [&](const std::string &path) {
                        return isSystemFile(system, path);
                    }), paths.end());
        return paths;
    }

    std::vector<std::string> paths;
    if (!scanningAllowed_) return paths;

    for (const std::string &dir : system.romDirs) {
        DIR *d = opendir(dir.c_str());
        if (!d) continue;

        while (dirent *entry = readdir(d)) {
            const std::string filename = entry->d_name;
            if (filename[0] == '.') continue;

            bool match = hasSuffix(filename, ".zip");
            for (const std::string &ext : system.romExts)
                if (hasSuffix(filename, ext)) match = true;

            if (match && !isSystemFile(system, filename)) paths.push_back(dir + "/" + filename);
        }
        closedir(d);
    }
    return paths;
}

const std::vector<Game> &LegacyGameLibrary::gamesOf(const GameSystem &system,
                                          bool organizeVersions) const {
    const std::string cacheKey = system.name + '\x1f' + system.dbKey + '\x1f' +
                                 (organizeVersions ? "organized" : "raw");
    const auto cached = gamesCache_.find(cacheKey);
    if (cached != gamesCache_.end()) return cached->second;

    std::vector<Game> games;
    const std::vector<std::string> paths = pathsOf(system);
    uint64_t fingerprint = hashText(1469598103934665603ULL, system.name);
    fingerprint = hashText(fingerprint, system.dbKey);
    for (const std::string &path : paths) fingerprint = hashText(fingerprint, path);
    if (organizeVersions && readVersionCache(versionCacheKey(system), fingerprint, games))
        return keep(cacheKey, system, std::move(games), organizeVersions);

    games.reserve(paths.size());
    for (const std::string &path : paths) games.push_back(makeStub(system, path));

    if (organizeVersions) games = organizeGames(system, std::move(games));

    sortByName(games);
    if (organizeVersions) writeVersionCache(versionCacheKey(system), fingerprint, games);
    return keep(cacheKey, system, std::move(games), organizeVersions);
}

// The stored groups are the name rule's; what the database's entries make of them is put on top, so a merge or rename needs no new cache.
const std::vector<Game> &LegacyGameLibrary::keep(const std::string &cacheKey, const GameSystem &system, std::vector<Game> games,
                                                 bool organizeVersions) const {
    if (!system.dbKey.empty()) {
        const GameEntries entries = database_->entriesFor(system.dbKey);
        if (!entries.files.empty()) {
            games = applyEntries(system, std::move(games), entries, organizeVersions);
            sortByName(games);
        }
    }
    return gamesCache_.emplace(cacheKey, std::move(games)).first->second;
}

void LegacyGameLibrary::dropGames() { gamesCache_.clear(); }

void LegacyGameLibrary::prepareGameCache(bool organizeVersions, const std::function<void(float)> &progress) const {
    size_t done = 0;
    for (const GameSystem &system : systems_) {
        gamesOf(system, organizeVersions);
        if (progress) progress(float(++done) / float(systems_.size()));
    }
}

void LegacyGameLibrary::clearPersistentGameCache() const { db::cache::clear(kVersionCache); }

bool LegacyGameLibrary::usingDatabase() const { return usingDatabase_; }
const GameDatabase &LegacyGameLibrary::database() const { return *database_; }
const std::vector<GameSystem> &LegacyGameLibrary::systems() const { return systems_; }
bool LegacyGameLibrary::pathsPreSorted(const GameSystem &system) const { return !system.dbKey.empty(); }
void LegacyGameLibrary::setScanningAllowed(bool allowed) { scanningAllowed_ = allowed; }
bool LegacyGameLibrary::scanningAllowed() const { return scanningAllowed_; }
void LegacyGameLibrary::setCoreAssociations(CoreAssociations *associations) { associations_ = associations; }
void LegacyGameLibrary::setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) { automaticHook_ = std::move(hook); }
void LegacyGameLibrary::setCoreRoots(std::vector<std::string> roots) { coreRoots_ = std::move(roots); }
