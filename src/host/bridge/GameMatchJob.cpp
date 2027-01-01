#include "bridge/GameMatchJob.h"

#include <strings.h>

#include "Screen.h"
#include "Downloader.h"
#include "GamePreview.h"
#include "MiniJson.h"
#include "Preferences.h"
#include "ScreenScraperNames.h"
#include "ScreenScraperSettings.h"
#include "TheGamesDBClient.h"
#include "TheGamesDbBoxart.h"
#include "TheGamesDbPlatforms.h"
#include "api/GameRefreshState.h"
#include "api/JsonWriter.h"
#include "api/LaunchInbox.h"

namespace {

int refuse(std::string &body, int status, const char *code, const char *title, const char *detail) {
    api::JsonWriter j;
    j.beginObject().key("type").value("about:blank").key("title").value(title).key("status").value(long(status)).key("code").value(code)
        .key("detail").value(detail).endObject();
    body = j.str();
    return status;
}

}  // namespace

int GameMatchJob::start(Context &context, AppLibraryAdapter &adapter, bool busy, const JsonValue &args, std::string &body) {
    if (running_ || busy) return refuse(body, 409, "busy", "Another search, refresh or library job is running", "Wait until it has finished.");
    const std::string source = args["source"].asString();
    const bool screenScraper = source == "screenscraper";
    if (screenScraper) {
        const ScreenScraperCredentials login = ScreenScraperSettings::load();
        if (!context.preferences.screenScraperEnabled() || !login.hasDeveloper() || !login.hasUser())
            return refuse(body, 409, "source_not_set_up", "ScreenScraper is not set up", "Switch it on and enter the login on the MiSTer (Settings, Game data).");
    } else if (context.theGamesDB.apiKey().empty()) {
        return refuse(body, 409, "source_not_set_up", "TheGamesDB is not set up", "Enter your API key on the MiSTer (Settings, Game data).");
    }
    AppLibraryAdapter::RefreshTarget target;
    if (!adapter.refreshTarget(args["system"].asString(), args["path"].asString(), target))
        return refuse(body, 404, "not_found", "The library does not list this game", "Scan the library.");

    entryId_ = args["entryId"].asString();
    source_ = source;
    systemKey_ = target.systemKey;
    query_ = args["query"].asString();
    if (query_.empty()) query_ = ScreenScraperNames::searchTitle(target.name);
    const bool anyPlatform = args["anyPlatform"].boolean;
    matches_.clear();
    if (query_.empty()) return refuse(body, 400, "invalid_request", "There is no title to search for", "Send q.");

    if (screenScraper) {
        const int systemId = ScreenScraperNames::boxartSystemId(systemKey_);
        if (!anyPlatform && systemId <= 0) return refuse(body, 409, "not_available", "ScreenScraper has no platform for this system", "Send platform=any.");
        context.preview.stop();   // the preview's own request would be in the way
        ScreenScraperService::Request request;
        request.kind = ScreenScraperService::Request::Kind::Search;
        request.searchTitle = query_;
        request.systemId = anyPlatform ? 0 : systemId;
        request.region = context.preferences.screenScraperRegion();
        context.preview.service().requestKept(request);
    } else {
        if (worker_.joinable()) worker_.join();
        workerDone_ = false;
        workerProblem_.clear();
        const std::string key = context.theGamesDB.apiKey(), system = systemKey_, query = query_;
        worker_ = std::thread([this, key, system, query, anyPlatform] {
            Downloader downloader;
            std::string note;
            std::vector<SourceMatch> found;
            const TheGamesDbBoxart::Outcome outcome = TheGamesDbBoxart::search(downloader, key, system, query, anyPlatform,
                                                                              std::string(api::kInboxDir) + "/match-answer", found, note);
            matches_ = std::move(found);
            if (outcome == TheGamesDbBoxart::Outcome::Failed || outcome == TheGamesDbBoxart::Outcome::LimitReached) workerProblem_ = note;
            workerDone_ = true;
        });
    }
    running_ = true;
    report("running", std::string());
    body = "{\"phase\":\"running\",\"results\":[]}";
    return 202;
}

void GameMatchJob::step(Context &context) {
    if (source_ == "screenscraper") {
        const ScreenScraperService::Snapshot snapshot = context.preview.service().keptSnapshot();
        if (snapshot.phase != ScreenScraperService::Phase::Ready && snapshot.phase != ScreenScraperService::Phase::Failed) return;
        matches_ = snapshot.matches;
        running_ = false;
        const bool ok = snapshot.search == ScreenScraperService::Result::Found || snapshot.search == ScreenScraperService::Result::NoMatch;
        report(ok ? "done" : "failed", ok ? std::string() : snapshot.message);
        context.preview.stop();
    } else if (workerDone_) {
        worker_.join();
        running_ = false;
        report(workerProblem_.empty() ? "done" : "failed", workerProblem_);
    }
}

void GameMatchJob::report(const char *phase, const std::string &detail) {
    const bool screenScraper = source_ == "screenscraper";
    const int own = ScreenScraperNames::systemId(systemKey_), art = ScreenScraperNames::boxartSystemId(systemKey_);
    const char *platform = theGamesDbPlatformName(systemKey_);
    api::JsonWriter j;
    j.beginObject().key("phase").value(phase).key("source").value(source_).key("query").value(query_).key("results").beginArray();
    for (const SourceMatch &m : matches_) {
        const bool matches = screenScraper ? m.platformId > 0 && (m.platformId == own || m.platformId == art)
                                           : platform && strcasecmp(m.platform.c_str(), platform) == 0;
        j.beginObject().key("gameId").value(long(m.id)).key("platformId").value(long(m.platformId)).key("platform").value(m.platform)
            .key("name").value(m.name).key("year").value(m.year).key("developer").value(m.developer).key("matchesSystem").value(matches).endObject();
    }
    j.endArray();
    if (!detail.empty()) j.key("detail").value(detail);
    j.endObject();
    api::writeMatchState(api::kInboxDir, entryId_, j.str());
}
