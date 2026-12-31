#pragma once

// The API service's own achievement lookup, for while a game runs and the menu GUI cannot be asked (docs/API.md, "Achievements while a game
// runs"): the saved set, else the ROM's hash, the game and its set, one game at a time on a low-priority thread. The files are the GUI's own.

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include "bridge/settings/RaLookup.h"

namespace apigui {

class RaLookupService {
public:
    // `enabled`: Settings -> RetroAchievements is on (asked at each lookup, the GUI may have changed it).
    RaLookupService(const RaFiles::Paths &paths, std::function<bool()> enabled, RaLookup::Http http = RaLookup::defaultHttp());
    ~RaLookupService();

    // The answer body. `core` is the system's core ("_Console/SNES", empty: none), `rom` the file (an archived one as "<zip>/<inner>").
    // Never waits for the network: a set that is not saved yet starts a lookup and answers phase "searching".
    // `refresh`: ask RetroAchievements again, also when a set is saved.
    std::string answer(const std::string &core, const std::string &rom, bool refresh);

private:
    struct Job {
        int console = 0;
        bool queued = false;
        std::string phase, message;   // the outcome of the last lookup: "" (a set was saved), "notFound" or "failed"
        long long finishedAt = 0;
    };
    void run();
    void look(const std::string &rom, int console);

    RaFiles::Paths paths_;
    std::function<bool()> enabled_;
    RaLookup::Http http_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::map<std::string, Job> jobs_;   // by ROM path
    std::deque<std::string> queue_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

}  // namespace apigui
