#pragma once

#include <string>
#include <vector>

#include "ScreenScraperService.h"
#include "bridge/AppLibraryAdapter.h"

struct Context;
class JsonValue;

// "Refresh one game" (docs/CURATION.md, R3; docs/API.md, "Curation"): fetches one game's data from ScreenScraper at once, for the API. The
// requests go through the GUI's one ScreenScraperService, so its pauses and limits hold; what arrives is put where the screens and the API read it.
class GameRefreshJob {
public:
    bool running() const { return running_; }
    // `args`: {"entryId", "system", "path", "data": [...], "replaceCover", "dryRun"}, checked by the service. Returns the HTTP status.
    int start(Context &context, AppLibraryAdapter &adapter, bool libraryJobRunning, const JsonValue &args, std::string &body);
    // Call while running(). True when something on screen changed.
    bool step(Context &context, AppLibraryAdapter &adapter);

private:
    void report(bool done, const std::string &detail);

    bool running_ = false;
    std::string entryId_, system_;
    AppLibraryAdapter::RefreshTarget target_;
    // As the answer names them: empty while there is no result, or when that kind was not asked for.
    std::string info_, video_, cover_, screenshots_;
    std::string written_;
};
