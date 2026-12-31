#pragma once

// The interface of the game library: the catalogue of systems and the games in them. Two sides implement it, LegacyGameLibrary (the flat files)
// and DbGameLibrary (SQLite); everything else uses GameLibrary, which draws from one of them (docs/MILESTONES.md, "Two ways behind one switch").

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

    // From the database (docs/CURATION.md); empty with the flat files.
    std::string entry;                // the id of the database entry
    std::string media;                // the name its screenshots and information are stored under, when that is not `name`
    std::vector<std::string> former;  // other titles it has or had: the search finds them
    // Under this name the game's screenshots and information are stored: a rename does not move them.
    const std::string &fileName() const { return media.empty() ? name : media; }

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

class CoreAssociations;

class BaseGameLibrary {
public:
    // Settings -> Cores -> System to core association: for each system with games (Arcade has no single core), which core it plays with.
    struct SystemCore {
        std::string key, name;
        std::string core;       // "GBA (DB9)"; empty when no core is associated
        std::string version;    // the date of that core's newest build, "2026-10-24"; empty when none or unknown
        bool chosen = false;    // the user chose this core (false: the automatic one)
    };
    struct CoreChoice {
        std::string id, core, version, group;
        bool current = false;
    };
    virtual ~BaseGameLibrary() = default;
    // What load() reads from the card besides the database: who keeps a loaded library watches these.
    static std::vector<std::string> watchedPaths();

    virtual bool load() = 0;
    // True when the catalogue came from our own game list (false: no game list built yet).
    virtual bool usingDatabase() const = 0;
    virtual const GameDatabase &database() const = 0;
    virtual const std::vector<GameSystem> &systems() const = 0;
    // Builds and caches path/name groups per system. Artwork remains unresolved until a screen needs a visible game's image; the cache is discarded
    // when load() refreshes ROMs.
    virtual const std::vector<Game> &gamesOf(const GameSystem &system, bool organizeVersions = true) const = 0;
    // `progress`, when given, is called with 0..1 as the systems are done (the splash bar).
    virtual void prepareGameCache(bool organizeVersions = true, const std::function<void(float)> &progress = nullptr) const = 0;
    virtual void clearPersistentGameCache() const = 0;
    // Forgets the lists built so far (the database's entries changed); references from gamesOf() are then invalid.
    virtual void dropGames() = 0;
    // Just the paths. Already sorted by display name when it comes from our own game list (one file, written that way); not sorted otherwise, since
    // sorting needs each name and getting that is exactly the part being deferred.
    virtual std::vector<std::string> pathsOf(const GameSystem &system) const = 0;
    // True for the case above: the caller can append entries in this order as it resolves them and never needs to re-sort.
    virtual bool pathsPreSorted(const GameSystem &system) const = 0;
    // Stops at the first match, so filtering the system list stays cheap.
    virtual bool hasGames(const GameSystem &system) const = 0;
    // Walking the game volume is what drops a marginally powered drive off the bus, so it never happens on its own: only when the user asks for a rescan.
    virtual void setScanningAllowed(bool allowed) = 0;
    virtual bool scanningAllowed() const = 0;
    virtual const GameSystem *findSystem(const std::string &name) const = 0;
    // The user's choice of a core per system (see CoreAssociations). Applied when the library loads, and again by applyCoreAssociations() after a choice
    // changed: a system with a chosen, installed core plays with it, every other keeps the core its scan found.
    virtual void setCoreAssociations(CoreAssociations *associations) = 0;
    virtual void applyCoreAssociations() = 0;
    // Cores come and go while the GUI runs (Update All, a file copied over): this looks at the installed ones again first.
    virtual std::vector<SystemCore> systemCores() = 0;
    // The cores a system can be given: first "Automatic" (empty id; `core` names what it would play with), then every installed core, each build once,
    // sorted by name. `current` marks the one in use.
    virtual std::vector<CoreChoice> coreChoices(const std::string &systemKey) = 0;
    // Gives a system a core (an id of coreChoices(), empty for the automatic one) and applies it at once. False when it could not be saved.
    virtual bool chooseCore(const std::string &systemKey, const std::string &choiceId) = 0;
    // The host may put another core in place of the automatic one for a system (RetroAchievements does). It gets the core as "_Console/NES", without a
    // date or variant, and returns the same path when it has nothing else. A core the user chose by hand is never passed through it.
    virtual void setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) = 0;
    // Where the cores are looked for: the mounted volumes, unless a test sets others.
    virtual void setCoreRoots(std::vector<std::string> roots) = 0;
    // The Arcade system, when the library has one: what the Arcade tab browses.
    virtual const GameSystem *arcadeSystem() const = 0;
    // Resolves the owning system from a ROM path, for entries that only store one.
    virtual const GameSystem *systemForPath(const std::string &path) const = 0;

    // What follows needs no side: pure functions of a system and a path (defined in LegacyGameLibrary.cpp).
    static std::vector<Game> organizeGames(const GameSystem &system, std::vector<Game> games);

    // Makes the list's games follow the database's entries (defined in GameGrouping.cpp): files of one entry are one game, files of two entries are
    // two, and the entry's name and title apply. A game whose files are just those of its entry stays as the name rule made it.
    static std::vector<Game> applyEntries(const GameSystem &system, std::vector<Game> games, const GameEntries &entries, bool organizeVersions);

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
};
