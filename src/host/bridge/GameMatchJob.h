#pragma once

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "SourceMatch.h"
#include "bridge/AppLibraryAdapter.h"

struct Context;
class JsonValue;

// "Which game is this?" (docs/CURATION.md, U9; docs/API.md, "Curation"): searches ScreenScraper or TheGamesDB for the API. ScreenScraper goes
// through the GUI's one service, so its pauses and limits hold; TheGamesDB runs in a thread of its own.
class GameMatchJob {
public:
    ~GameMatchJob() { if (worker_.joinable()) worker_.join(); }
    bool running() const { return running_; }
    // `args`: {"entryId", "system", "path", "source", "query", "anyPlatform"}, checked by the service. Returns the HTTP status.
    int start(Context &context, AppLibraryAdapter &adapter, bool busy, const JsonValue &args, std::string &body);
    // Call while running().
    void step(Context &context);

private:
    void report(const char *phase, const std::string &detail);

    bool running_ = false;
    std::string entryId_, source_, query_, systemKey_;
    std::vector<SourceMatch> matches_;
    std::thread worker_;
    std::atomic<bool> workerDone_{false};
    std::string workerProblem_;
};
