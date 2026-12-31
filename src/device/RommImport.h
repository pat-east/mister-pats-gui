#pragma once

#include <atomic>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "RommIndex.h"
#include "RommSettings.h"

// The RomM part of Settings -> Game data -> Game info: reads every platform of the user's RomM server (GET /api/platforms) and its
// ROMs page by page (GET /api/roms), keeps the ones that are games of the game list (by file name or the folder an MGL mounts, RommGameList), and writes one
// RommIndex file per system. All of it runs on a worker thread; the frame loop only polls.
//
// Which system a RomM platform is, is not guessed from its name: it is the system most of its files belong to. So a platform
// called "genesis" on the server lands on the MiSTer's MegaDrive folder because that is where its games are.
class RommImport {
public:
    // One system of the game list: its database key and the paths of its games.
    struct System { std::string key, name; std::vector<std::string> paths; };

    ~RommImport();
    void begin(const RommCredentials &login, std::vector<System> systems, const std::string &directory);
    void cancel();
    bool running() const { return running_.load(); }

    float progress() const;
    std::string statusLine() const;

    // After the end (running() false).
    bool ok() const { return ok_; }
    const std::string &error() const { return error_; }
    size_t systems() const { return systemsWritten_; }
    size_t games() const { return games_; }
    size_t rated() const { return rated_; }

private:
    void run(RommCredentials login, std::vector<System> systems, std::string directory);
    void join();

    std::thread worker_;
    std::atomic<bool> running_{false}, cancel_{false};
    std::atomic<size_t> platformsDone_{0}, platformsTotal_{0};
    mutable std::mutex mutex_;
    std::string current_;   // the platform being read
    bool ok_ = false;
    std::string error_;
    size_t systemsWritten_ = 0, games_ = 0, rated_ = 0;
};
