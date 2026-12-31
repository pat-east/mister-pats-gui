#pragma once

// What the read endpoints of the library need from the device, behind an interface so the tests answer without a MiSTer (docs/API.md).
// The real one is DeviceLibrary (Library, Favorites, HiddenSystems, History of src/device/). Every call is self-contained: nothing is
// kept between two requests, so the service's memory goes back down after a search.

#include <memory>
#include <string>
#include <vector>

namespace api {

struct LibSystem {
    std::string name;
    std::string group;
    bool hidden = false;
    long gameCount = 0;     // files recorded for the system; games that share a title are counted once in the lists
    bool arcade = false;
    bool hasCore = false;
};

struct LibVersion {
    std::string path;
    std::string label;
};

// The facts about a game (libretro database and LaunchBox); empty means unknown. Only filled when asked for.
struct LibFacts {
    bool known = false;
    std::string developer, publisher, genre, year, players, rating, ratingVotes;
};

struct LibGame {
    std::string path;                  // the first version's file; the id is made from it
    std::string title;
    std::vector<LibVersion> versions;  // empty when there is one file
    LibFacts facts;                    // only with withFacts
    std::string media{};               // the name its screenshots and information are stored under, when that is not the title
    std::vector<std::string> former{}; // other titles it has or had (renamed, merged): the search finds them
};

// What RetroAchievements is asked about: the system's core and the ROM file (an archived one as "<zip>/<inner>"). Empty: it has no sets for this.
struct RaRom {
    std::string core, file;
};

class LibrarySource {
public:
    virtual ~LibrarySource() = default;
    // Sorted by name.
    virtual std::vector<LibSystem> systems() = 0;
    // In title order, versions grouped, as the GUI shows them. Empty for an unknown system.
    // withFacts: fill `facts` too (reads the system's facts files).
    virtual std::vector<LibGame> gamesOf(const std::string &systemName, bool withFacts = false) = 0;
    // The game facts exist on the card (Settings → Game data → Game info was run for at least one system).
    virtual bool gameInfoAvailable() = 0;
    // The version of a game the user played last (one of `paths`), empty when none; used to pick a version when the caller names none.
    virtual std::string recentVersion(const std::string &systemName, const std::string &title, const std::vector<std::string> &paths) {
        (void)systemName; (void)title; (void)paths;
        return std::string();
    }
    // The game (its id's path) that has this file as a version, empty when unknown; ties a running game back to its id.
    virtual std::string gamePathOf(const std::string &systemName, const std::string &versionPath) {
        (void)systemName;
        return versionPath;
    }
    // The ROM of a version's file, empty when the system cannot have achievements (arcade, no core).
    virtual RaRom raRom(const std::string &systemName, const std::string &versionPath) {
        (void)systemName; (void)versionPath;
        return RaRom();
    }
    // A picture file already on the card, as bytes. kind: "cover" (size: small, grid, home or detail) or "screenshot" (index from 0).
    // False when there is none. Only BMP, PNG and JPEG files; nothing is fetched or converted.
    virtual bool art(const std::string &systemName, const LibGame &game, const std::string &kind, const std::string &size, int index, std::string &bytes, std::string &mime) {
        (void)systemName; (void)game; (void)kind; (void)size; (void)index; (void)bytes; (void)mime;
        return false;
    }
    // Whether art() would find that picture, without reading it.
    virtual bool hasArt(const std::string &systemName, const LibGame &game, const std::string &kind, int index) {
        std::string bytes, mime;
        return art(systemName, game, kind, "grid", index, bytes, mime);
    }
    // For each game, whether a cover file is on the card (the same files art() would serve). Implementations read each folder once.
    virtual std::vector<bool> hasCovers(const std::string &systemName, const std::vector<LibGame> &games) {
        std::vector<bool> out;
        for (const LibGame &game : games) out.push_back(hasArt(systemName, game, "cover", 0));
        return out;
    }
    // The library changed on disk (a game came, went or was renamed): the next call reads it again.
    virtual void invalidate() {}
    // Paths of the favorites and of Recently played (any version of a game counts for the game).
    virtual std::vector<std::string> favoritePaths() = 0;
    virtual std::vector<std::string> recentPaths() = 0;
    // The description the GUI shows for the game, read from the card (nothing is fetched); empty when none is stored. Whether the GUI
    // displays descriptions (showDescriptions) does not matter here. Only for the single game, never for lists.
    virtual std::string overview(const std::string &systemName, const LibGame &game) {
        (void)systemName; (void)game;
        return std::string();
    }
    // The single game's facts as the GUI's screen shows them: what ScreenScraper told wins over `facts` (libretro, LaunchBox), TheGamesDB
    // fills a year or player count that is still empty. Never for lists.
    virtual void sourceFacts(const std::string &systemName, const LibGame &game, LibFacts &facts) {
        (void)systemName; (void)game; (void)facts;
    }
    // Size of a game file in bytes, -1 when unknown (a disc game's folder).
    virtual long long fileSize(const std::string &path) = 0;
};

// The device's library (DeviceLibrary.cpp). The development build of the service (src/api/host/Main.cpp) answers with a small made-up one.
std::shared_ptr<LibrarySource> makeLibrarySource();

}  // namespace api
