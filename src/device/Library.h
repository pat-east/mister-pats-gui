#pragma once

#include "Paths.h"
#include "Artwork.h"
#include "CoreIndex.h"

#include <functional>
#include <string>
#include <map>
#include <vector>

#include "GameDatabase.h"

struct Game {
    struct Variant { std::string path; std::string label; };
    std::string path;        // ROM or archive on disk
    std::string name;        // display name, extension stripped
    std::vector<Variant> versions; // populated when several ROMs share a visible title
    std::string boxart;      // candidate path, may not exist
    std::string background;  // candidate "-BG" path, may not exist

    // A quarter of a real library sits in subfolders — "NES/Japan/…" and the like — while
    // the artwork stays in the system's own media folder. These are that second place to
    // look, and are empty when the game sits directly in the system directory.
    std::string boxartFallback;
    std::string backgroundFallback;
    std::vector<std::string> boxartCandidates;
    std::vector<std::string> backgroundCandidates;

    bool isArchive() const;
};

struct GameSystem {
    std::string name;                     // e.g. "SNES"
    std::string group;                    // e.g. "Consoles"
    std::string core;                     // e.g. "_Console/SNES", empty when unmatched; the user's choice (CoreAssociations) when there is one
    std::string scannedCore;              // the core the scan found, before a choice
    bool coreChosen = false;              // the user gave this system its core by hand: nothing swaps it for another at the start
    std::string dbKey;                    // this system's file in the game database, if any
    std::vector<std::string> romDirs;     // existing directories only
    std::vector<std::string> romExts;
    std::vector<std::string> mediaDirs;   // existing boxart directories
    int fileIndex = 1;                    // file slot in the core menu
    char fileType = 'f';                  // 'f' file, 's' disk slot (CD based cores)
    bool discBased = false;               // games are folders of tracks, not single files

    // Arcade is the one system with no single core: every .mra names its own, and MiSTer's
    // own loader picks it. `core` stays empty, and launching hands the .mra straight to
    // load_core instead of going through an .mgl (see docs/ARCADE.md).
    bool isArcade = false;

    bool launchable() const { return isArcade || !core.empty(); }
};

// The catalogue of systems and the games in them.
//
// The systems and games come from our own game database (GameDatabase); without one the catalogue is empty until the
// game list is built.
class CoreAssociations;

class Library {
public:
    explicit Library(const std::string &databaseDirectory = GameDatabase::kDirectory) : database_(databaseDirectory) {}

    bool load();

    // True when the catalogue came from our own database (false: no game list built yet).
    bool usingDatabase() const { return usingDatabase_; }
    const GameDatabase &database() const { return database_; }

    const std::vector<GameSystem> &systems() const { return systems_; }
    // Builds and caches path/name groups per system. Artwork remains unresolved until a
    // screen needs a visible game's image; the cache is discarded when load() refreshes ROMs.
    const std::vector<Game> &gamesOf(const GameSystem &system,
                                     bool organizeVersions = true) const;
    // `progress`, when given, is called with 0..1 as the systems are done (the splash bar).
    void prepareGameCache(bool organizeVersions = true, const std::function<void(float)> &progress = nullptr) const;
    void clearPersistentGameCache() const;
    static std::vector<Game> organizeGames(const GameSystem &system, std::vector<Game> games);

    // Just the paths. Already sorted by display name when it comes from our own database (one
    // file, written that way); not sorted otherwise, since sorting needs each name and getting
    // that is exactly the part being deferred.
    std::vector<std::string> pathsOf(const GameSystem &system) const;

    // True for the case above: the caller can append entries in this order as it resolves
    // them and never needs to re-sort once every path has been turned into a Game.
    bool pathsPreSorted(const GameSystem &system) const { return !system.dbKey.empty(); }

    // Stops at the first match, so filtering the system list stays cheap.
    bool hasGames(const GameSystem &system) const;


    // Walking the game volume is what drops a marginally powered drive off the bus,
    // so it never happens on its own — only when the user asks for a rescan.
    void setScanningAllowed(bool allowed) { scanningAllowed_ = allowed; }
    bool scanningAllowed() const { return scanningAllowed_; }

    const GameSystem *findSystem(const std::string &name) const;

    // The user's choice of a core per system (see CoreAssociations). Applied when the library loads, and again by applyCoreAssociations() after
    // a choice changed: a system with a chosen, installed core plays with it, every other keeps the core its scan found.
    void setCoreAssociations(CoreAssociations *associations) { associations_ = associations; }
    void applyCoreAssociations();

    // Settings -> Cores -> System to core association: for each system with games (Arcade has no single core), which core it plays with.
    struct SystemCore {
        std::string key, name;
        std::string core;       // "GBA (DB9)"; empty when no core is associated
        std::string version;    // the date of that core's newest build, "2026-10-24"; empty when none or unknown
        bool chosen = false;    // the user chose this core (false: the automatic one)
    };
    // Cores come and go while the GUI runs (Update All, a file copied over): this looks at the installed ones again first.
    std::vector<SystemCore> systemCores();

    // The cores a system can be given: first "Automatic" (empty id; `core` names what it would play with), then every installed core,
    // each build once, sorted by name. `current` marks the one in use.
    struct CoreChoice {
        std::string id, core, version, group;
        bool current = false;
    };
    std::vector<CoreChoice> coreChoices(const std::string &systemKey);

    // Gives a system a core (an id of coreChoices(), empty for the automatic one) and applies it at once. False when it could not be saved.
    bool chooseCore(const std::string &systemKey, const std::string &choiceId);

    // The host may put another core in place of the automatic one for a system (RetroAchievements does, when it is on and has a core for the
    // system). It gets the core as "_Console/NES", without a date or variant, and returns the same path when it has nothing else. A core
    // the user chose by hand is never passed through it.
    void setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) { automaticHook_ = std::move(hook); }

    // Where the cores are looked for: the mounted volumes, unless a test sets others.
    void setCoreRoots(std::vector<std::string> roots) { coreRoots_ = std::move(roots); }

    // The Arcade system, when the library has one — what the Arcade tab browses.
    const GameSystem *arcadeSystem() const;

    // Resolves the owning system from a ROM path, for entries that only store one.
    const GameSystem *systemForPath(const std::string &path) const;

    // Rebuilds a game entry from a stored path, e.g. when restoring favourites. Artwork
    // candidate paths are composed without touching the drive.
    static Game makeGame(const GameSystem &system, const std::string &path,
                         ArtworkVariant variant = ArtworkVariant::Full);

    // Just the path and display name — no I/O, safe to call for every candidate in a library
    // at once. Artwork candidates are added later for what actually gets drawn.
    static Game makeStub(const GameSystem &system, const std::string &path);

    // Just the display name makeGame() would give a path, without any of the I/O that also
    // does — pure string work, safe to call for every candidate up front when their order
    // needs deciding before anything about them has actually been resolved.
    static std::string nameFor(const GameSystem &system, const std::string &path);

    // Filters known boot media and utilities from both newly built and older databases.
    static bool isSystemFile(const GameSystem &system, const std::string &path);

    // Builds an ordered list of artwork paths for a specific view without filesystem I/O.
    // The image worker tries these candidates in order so path checks never stall navigation.
    static void resolveArtwork(const GameSystem &system, Game &game, ArtworkVariant variant);

    // Optional overrides, one system per line:  <NAME>  <index>  [f|s]
    // The right slot depends on the core's own menu and cannot be derived from the
    // filesystem, so it stays adjustable without rebuilding.
    static constexpr const char *kOverridesFile = MISTER_PAT_ROOT "/systems.conf";

private:
    struct CoreEntry {
        std::string key;      // normalised name used for matching
        std::string relPath;  // e.g. "_Console/SNES"
    };

    void indexCores();
    std::string matchCore(const GameSystem &system) const;
    bool loadFromDatabase();
    void applySlotDefaults();
    void applyOverrides();

    std::vector<GameSystem> systems_;
    std::vector<CoreEntry> cores_;
    GameDatabase database_;
    // A system of the database whose few recorded files could all be core support files (a boot ROM, a database
    // file) is not a system with games; answered once per system and kept (see hasGames).
    mutable std::map<std::string, bool> dbHasGames_;
    CoreIndex scanCores() const;
    std::string automaticFor(const std::vector<CoreIndex::Build> &builds, const std::string &scanned) const;
    CoreAssociations *associations_ = nullptr;
    std::vector<std::string> coreRoots_;
    std::function<std::string(const std::string &)> automaticHook_;
    bool usingDatabase_ = false;
    bool scanningAllowed_ = false;
    mutable std::map<std::string, std::vector<Game>> gamesCache_;
};
