#include "GameNames.h"
#include "MraFile.h"
#include "KeptFile.h"
#include "SettingsText.h"
#include "LegacyGameLibrary.h"
#include "GameFolders.h"

#include "CoreAssociations.h"
#include "CoreIndex.h"
#include "SystemCatalog.h"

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
constexpr const char *kVersionCacheDir = MISTER_PAT_ROOT "/version-groups";
constexpr unsigned kVersionCacheFormat = 3;   // 2: an MSU-1 title is grouped with the game it is a short name of; 3: a folder of disks is one game, TOSEC names

uint64_t hashText(uint64_t hash, const std::string &text) {
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    hash ^= 0xff;
    return hash * 1099511628211ULL;
}

std::string cacheFileKey(const GameSystem &system) {
    uint64_t hash = hashText(1469598103934665603ULL, system.name);
    hash = hashText(hash, system.dbKey);
    char value[17];
    std::snprintf(value, sizeof(value), "%016llx", static_cast<unsigned long long>(hash));
    return std::string(kVersionCacheDir) + "/" + value + ".cache";
}

bool readVersionCache(const std::string &file, uint64_t fingerprint,
                      std::vector<Game> &games) {
    std::ifstream in(file);
    unsigned format = 0;
    uint64_t storedFingerprint = 0;
    size_t count = 0;
    if (!(in >> format >> storedFingerprint >> count) || format != kVersionCacheFormat ||
        storedFingerprint != fingerprint || count > 1000000) return false;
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

void writeVersionCache(const std::string &file, uint64_t fingerprint,
                       const std::vector<Game> &games) {
    mkdir(kVersionCacheDir, 0755);
    const std::string temporary = file + ".tmp";
    std::ofstream out(temporary.c_str(), std::ios::trunc);
    if (!out) return;
    out << kVersionCacheFormat << ' ' << fingerprint << ' ' << games.size() << '\n';
    for (const Game &game : games) {
        out << std::quoted(game.path) << ' ' << std::quoted(game.name) << ' '
            << game.versions.size() << '\n';
        for (const Game::Variant &version : game.versions)
            out << std::quoted(version.path) << ' ' << std::quoted(version.label) << '\n';
    }
    out.close();
    if (out) rename(temporary.c_str(), file.c_str());
    else unlink(temporary.c_str());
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

// "MSU1", "MSU-1", "MSU 1" or "MSU_1" in a name (the same rule as isMsuVersion in app/Library.h, which the device side must not include).
bool isMsuName(const std::string &name) {
    std::string lower;
    for (char c : name) lower += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    for (size_t at = lower.find("msu"); at != std::string::npos; at = lower.find("msu", at + 1)) {
        size_t next = at + 3;
        if (next < lower.size() && (lower[next] == '-' || lower[next] == ' ' || lower[next] == '_')) ++next;
        if (next < lower.size() && lower[next] == '1') return true;
    }
    return false;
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

} // namespace

bool Game::isArchive() const { return hasSuffix(path, ".zip"); }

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
    if (slash != std::string::npos) {
        const std::string media = path.substr(0, slash) + "/media/" + game.name;
        game.boxartCandidates = boxartCandidates(media, variant);
        game.backgroundCandidates = backgroundCandidates(
            media + "-BG", variant != ArtworkVariant::Full && variant != ArtworkVariant::Detail);
        game.boxart = game.boxartCandidates.front();
        game.background = game.backgroundCandidates.front();
    }

    // Games organised into subfolders keep their artwork one level up, in the system's own
    // media folder, because that is where a scraper puts it.
    for (const std::string &dir : system.romDirs) {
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
        for (const std::string &path : database_->pathsFor(system.dbKey))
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
        std::vector<std::string> paths = database_->pathsFor(system.dbKey);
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
    if (organizeVersions && readVersionCache(cacheFileKey(system), fingerprint, games))
        return gamesCache_.emplace(cacheKey, std::move(games)).first->second;

    games.reserve(paths.size());
    for (const std::string &path : paths) games.push_back(makeStub(system, path));

    if (organizeVersions) games = organizeGames(system, std::move(games));

    std::sort(games.begin(), games.end(), [](const Game &a, const Game &b) {
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    auto inserted = gamesCache_.emplace(cacheKey, std::move(games));
    if (organizeVersions) writeVersionCache(cacheFileKey(system), fingerprint, inserted.first->second);
    return inserted.first->second;
}

void LegacyGameLibrary::prepareGameCache(bool organizeVersions, const std::function<void(float)> &progress) const {
    size_t done = 0;
    for (const GameSystem &system : systems_) {
        gamesOf(system, organizeVersions);
        if (progress) progress(float(++done) / float(systems_.size()));
    }
}

void LegacyGameLibrary::clearPersistentGameCache() const {
    DIR *dir = opendir(kVersionCacheDir);
    if (!dir) return;
    while (dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.size() > 6 && name.compare(name.size() - 6, 6, ".cache") == 0)
            unlink((std::string(kVersionCacheDir) + "/" + name).c_str());
    }
    closedir(dir);
}

std::vector<Game> BaseGameLibrary::organizeGames(const GameSystem &system, std::vector<Game> games) {
    if (system.isArcade) {
        std::vector<Game> arcadeGroups;
        std::vector<Game> ordinary;
        std::map<std::string, size_t> groupByTitle;
        std::vector<Game> ungroupedAlternatives;
        for (Game &game : games) {
            const std::string title = arcadeAlternativeTitle(game.path);
            if (title.empty()) { ordinary.push_back(std::move(game)); continue; }
            std::vector<std::string> labels;
            const std::string cleanFilename = versionTitle(game.name, &labels);
            const std::string key = versionKey(title);
            std::string label;
            for (const std::string &part : labels) {
                if (!label.empty()) label += ", ";
                label += part;
            }
            if (label.empty() && cleanFilename.size() > title.size() &&
                versionKey(cleanFilename.substr(0, title.size())) == key)
                label = trim(cleanFilename.substr(title.size()));
            if (label.empty()) label = "Standard";
            game.name = title;
            auto found = groupByTitle.find(key);
            if (found == groupByTitle.end()) {
                groupByTitle[key] = arcadeGroups.size();
                game.versions.push_back({game.path, label});
                arcadeGroups.push_back(std::move(game));
            } else {
                arcadeGroups[found->second].versions.push_back({game.path, label});
            }
        }
        for (Game &game : ordinary) {
            std::vector<std::string> labels;
            const std::string clean = versionTitle(game.name, &labels);
            auto found = groupByTitle.find(versionKey(clean));
            if (found == groupByTitle.end()) {
                ungroupedAlternatives.push_back(std::move(game));
                continue;
            }
            std::string label;
            for (const std::string &part : labels) {
                if (!label.empty()) label += ", ";
                label += part;
            }
            if (label.empty()) label = "Standard";
            arcadeGroups[found->second].versions.push_back({game.path, label});
        }
        for (Game &group : arcadeGroups) {
            if (group.versions.size() <= 1) group.versions.clear();
        }
        games = std::move(arcadeGroups);
        games.insert(games.end(), std::make_move_iterator(ungroupedAlternatives.begin()),
                     std::make_move_iterator(ungroupedAlternatives.end()));
    }

    // A folder below the system's folder that holds the disks (or tapes, or files) of one game is that game, named like the folder: the folder says which files
    // belong together, whatever they are called. It counts when it holds several files and all of them are one title once the tags and the disk are
    // left out. A folder with several titles only sorts: each file stays a game.
    if (!system.isArcade && !system.discBased) {
        static const std::set<std::string> kinds = {"d64", "g64", "d81", "d71", "t64", "tap", "adf", "adz", "dms", "ipf", "st", "msa", "dim", "dsk", "do",
                                                    "po", "nib", "woz", "d88", "ssd", "dsd", "atr", "xfd", "p", "cas", "cdt", "tzx"};
        const auto isDiskFile = [](const std::string &path) {
            const size_t dot = path.find_last_of('.');
            if (dot == std::string::npos) return false;
            std::string ext = path.substr(dot + 1);
            for (char &c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
            return kinds.count(ext) > 0;
        };
        std::set<std::string> top;   // the system's folder, also the same folder on another drive (games/C64 on the SD card and on USB)
        for (std::string dir : system.romDirs) { dir = stripTrailingSlash(dir); top.insert(dir); top.insert(lastComponent(dir)); }
        std::map<std::string, std::vector<size_t>> folders;   // folder -> its files in `games`
        for (size_t i = 0; i < games.size(); ++i) {
            if (!games[i].versions.empty() || !isDiskFile(games[i].path)) continue;
            const size_t slash = games[i].path.find_last_of('/');
            if (slash == std::string::npos) continue;
            const std::string folder = games[i].path.substr(0, slash);
            if (!top.count(folder) && !top.count(lastComponent(folder))) folders[folder].push_back(i);
        }
        std::set<size_t> merged;
        std::map<size_t, Game> replacement;   // the place of the folder's first file -> the game
        for (const auto &entry : folders) {
            if (entry.second.size() < 2) continue;
            std::set<std::string> titles;
            for (size_t i : entry.second) {
                std::vector<std::string> ignored;
                titles.insert(versionKey(versionTitle(games[i].name, &ignored)));
            }
            if (titles.size() != 1) continue;
            Game folderGame;
            folderGame.name = lastComponent(entry.first);
            std::vector<size_t> order = entry.second;
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return games[a].path < games[b].path; });
            for (size_t i : order) {
                std::vector<std::string> labels;
                versionTitle(games[i].name, &labels);
                std::string label;
                for (const std::string &part : labels) label += (label.empty() ? "" : ", ") + part;
                folderGame.versions.push_back({games[i].path, label.empty() ? "Standard" : label});
            }
            folderGame.path = folderGame.versions.front().path;
            for (size_t i : entry.second) merged.insert(i);
            replacement[order.front()] = std::move(folderGame);
        }
        if (!merged.empty()) {
            std::vector<Game> rebuilt;
            for (size_t i = 0; i < games.size(); ++i) {
                const auto found = replacement.find(i);
                if (found != replacement.end()) { rebuilt.push_back(std::move(found->second)); continue; }
                if (!merged.count(i)) rebuilt.push_back(std::move(games[i]));
            }
            games = std::move(rebuilt);
        }
    }

    // An MSU-1 patch often carries a shorter name than the game ("R-Type III (USA) (MSU1)" for "R-Type III - The Third Lightning (USA)"). When every file
    // of a title is an MSU-1 version and exactly one other title is that name followed by " - ...", the MSU-1 files are versions of that game.
    std::map<std::string, std::string> aliasTitle;   // key of the short title -> the longer game's title
    {
        struct Seen { std::string clean; bool onlyMsu = true; };
        std::map<std::string, Seen> titles;
        for (const Game &game : games) {
            if (!game.versions.empty()) continue;
            std::vector<std::string> labels;
            const std::string clean = versionTitle(game.name, &labels);
            Seen &seen = titles[versionKey(clean)];
            seen.clean = clean;
            if (!isMsuName(game.name)) seen.onlyMsu = false;
        }
        for (const auto &entry : titles) {
            if (!entry.second.onlyMsu) continue;
            const std::string prefix = entry.first + " - ";
            const std::string *target = nullptr;
            int candidates = 0;
            for (auto it = titles.lower_bound(prefix); it != titles.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
                if (it->second.onlyMsu) continue;
                target = &it->second.clean;
                ++candidates;
            }
            if (candidates == 1) aliasTitle[entry.first] = *target;
        }
    }
    const auto canonical = [&](const std::string &clean) {
        const auto found = aliasTitle.find(versionKey(clean));
        return found == aliasTitle.end() ? clean : found->second;
    };

    std::map<std::string, bool> markedTitles;
    for (const Game &game : games) {
        std::vector<std::string> labels;
        const std::string clean = canonical(versionTitle(game.name, &labels));
        if (!labels.empty()) markedTitles[versionKey(clean)] = true;
    }
    std::map<std::string, size_t> grouped;
    std::vector<Game> organized;
    organized.reserve(games.size());
    for (Game &game : games) {
        if (!game.versions.empty()) {
            organized.push_back(std::move(game));
            continue;
        }
        std::vector<std::string> labels;
        const std::string clean = canonical(versionTitle(game.name, &labels));
        const std::string key = versionKey(clean);
        if (labels.empty() && markedTitles.find(key) == markedTitles.end()) {
            if (game.name != clean) {
                game.name = clean;
            }
            organized.push_back(std::move(game));
            continue;
        }
        game.name = clean;
        std::string label = labels.empty() ? "Standard" : labels.front();
        for (size_t i = 1; i < labels.size(); ++i) label += ", " + labels[i];
        auto found = grouped.find(key);
        if (found == grouped.end()) {
            game.versions.push_back({game.path, label});
            grouped.emplace(key, organized.size());
            organized.push_back(std::move(game));
        } else {
            organized[found->second].versions.push_back({game.path, label});
        }
    }
    for (Game &game : organized) {
        if (game.versions.size() <= 1) game.versions.clear();
    }
    return organized;
}

bool LegacyGameLibrary::usingDatabase() const { return usingDatabase_; }
const GameDatabase &LegacyGameLibrary::database() const { return *database_; }
const std::vector<GameSystem> &LegacyGameLibrary::systems() const { return systems_; }
bool LegacyGameLibrary::pathsPreSorted(const GameSystem &system) const { return !system.dbKey.empty(); }
void LegacyGameLibrary::setScanningAllowed(bool allowed) { scanningAllowed_ = allowed; }
bool LegacyGameLibrary::scanningAllowed() const { return scanningAllowed_; }
void LegacyGameLibrary::setCoreAssociations(CoreAssociations *associations) { associations_ = associations; }
void LegacyGameLibrary::setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) { automaticHook_ = std::move(hook); }
void LegacyGameLibrary::setCoreRoots(std::vector<std::string> roots) { coreRoots_ = std::move(roots); }
