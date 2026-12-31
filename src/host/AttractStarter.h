#pragma once

// GUI side of the attract mode (docs: _vnext/ATTRACT-MODE.md): picks the games, writes the queue file and starts the helper
// (`mister-gui --attract`, src/host/attract/) as a detached process that outlives the GUI. The helper itself is lean; everything that needs
// the library, the favourites or the launcher lives here.

#include <random>
#include <string>

class Favorites;
class Playlists;
class History;
class Launcher;
class GameLibrary;

class AttractStarter {
public:
    struct Settings {
        std::string source = "all";   // "all", "favorites", "recent", "playlist:<id>" or "system:<NAME>"
        int gameMinutes = 5;
        bool confirmOnRight = false;
    };

    static constexpr size_t kQueueSize = 120;   // about ten hours at five minutes a game; the helper reshuffles when it runs out

    AttractStarter(GameLibrary &library, const Favorites &favorites, const Playlists &playlists, const History &history, Launcher &launcher)
        : library_(library), favorites_(favorites), playlists_(playlists), history_(history), launcher_(launcher) {}

    // Builds the queue and starts the helper. False (with error()) when there is nothing to play or the helper cannot be started.
    bool start(const Settings &settings);
    const std::string &error() const { return error_; }

    // Hands over what the player kept with Start: the helper leaves /tmp/mister-attract/played, which goes into the history here.
    // Called when the GUI starts (the file is gone afterwards).
    static void importPlayed(History &history, const GameLibrary &library);

    // The first version plays cartridge systems, handhelds and arcade (not computers, disc systems, utilities).
    static bool isEligible(const struct GameSystem &system);

private:
    bool stopOldHelper();
    bool spawnHelper(const std::string &queuePath);

    GameLibrary &library_;
    const Favorites &favorites_;
    const Playlists &playlists_;
    const History &history_;
    Launcher &launcher_;
    std::string error_;
};
