#include "bridge/GameRefreshJob.h"
#include "RegionOrder.h"

#include <algorithm>
#include <unistd.h>

#include "Screen.h"
#include "GamePreview.h"
#include "MiniJson.h"
#include "Preferences.h"
#include "ScreenScraperNames.h"
#include "ScreenScraperSettings.h"
#include "api/GameRefreshState.h"
#include "api/JsonWriter.h"
#include "api/LaunchInbox.h"

namespace {

using Result = ScreenScraperService::Result;

const std::string kCoverFile = std::string(api::kInboxDir) + "/refresh-cover";
const std::string kShotBase = std::string(api::kInboxDir) + "/refresh-shot-";

std::string nameOf(Result result) {
    switch (result) {
        case Result::Found: return "found";
        case Result::NoMatch: return "no_match";
        case Result::Refused: return "refused";
        case Result::AllowanceUsedUp: return "allowance_used_up";
        case Result::Unavailable: return "unavailable";
        case Result::NotAsked:
        case Result::Pending: break;
    }
    return std::string();
}

void removeTemporary() {
    unlink(kCoverFile.c_str());
    for (int i = 1; i <= 4; ++i) unlink((kShotBase + std::to_string(i)).c_str());
}

int refuse(std::string &body, int status, const char *code, const char *title, const char *detail) {
    api::JsonWriter j;
    j.beginObject().key("type").value("about:blank").key("title").value(title).key("status").value(long(status)).key("code").value(code)
        .key("detail").value(detail).endObject();
    body = j.str();
    return status;
}

}  // namespace

int GameRefreshJob::start(Context &context, AppLibraryAdapter &adapter, bool libraryJobRunning, const JsonValue &args, std::string &body) {
    if (running_ || libraryJobRunning)
        return refuse(body, 409, "busy", "Another refresh or library job is running", "Wait until it has finished.");
    const ScreenScraperCredentials login = ScreenScraperSettings::load();
    if (!context.preferences.screenScraperEnabled() || !login.hasDeveloper() || !login.hasUser())
        return refuse(body, 409, "source_not_set_up", "ScreenScraper is not set up", "Switch it on and enter the login on the MiSTer (Settings, Game data).");

    AppLibraryAdapter::RefreshTarget target;
    const std::string system = args["system"].asString(), path = args["path"].asString();
    if (!adapter.refreshTarget(system, path, target)) return refuse(body, 404, "not_found", "The library does not list this game", "Scan the library.");

    const auto wanted = [&](const char *kind) {
        for (const JsonValue &item : args["data"].items)
            if (item.asString() == kind) return true;
        return false;
    };
    const bool info = wanted("info"), video = wanted("video"), screenshots = wanted("screenshots");
    const bool coverKept = wanted("cover") && target.hasCover && !args["replaceCover"].boolean;
    const bool cover = wanted("cover") && !coverKept;

    ScreenScraperService &service = context.preview.service();
    if (args["dryRun"].boolean) {
        api::JsonWriter j;
        j.beginObject().key("dryRun").value(true).key("sources").beginArray().value("screenscraper").endArray().key("data").beginArray();
        if (info) j.value("info");
        if (video) j.value("video");
        if (cover) j.value("cover");
        if (screenshots) j.value("screenshots");
        j.endArray().key("kept").beginArray();
        if (coverKept) j.value("cover");
        j.endArray();
        const ScreenScraperService::Account account = service.account();
        if (account.state == ScreenScraperService::AccountState::Ok)
            j.key("allowance").beginObject().key("usedToday").value(long(account.requestsToday)).key("perDay")
                .value(long(account.maxRequestsPerDay)).endObject();
        j.endObject();
        body = j.str();
        return 200;
    }

    entryId_ = args["entryId"].asString();
    system_ = system;
    target_ = target;
    info_ = video_ = screenshots_ = written_ = std::string();
    cover_ = coverKept ? "kept" : "";
    running_ = true;
    removeTemporary();

    if (info || video || cover || screenshots) {
        context.preview.stop();   // the preview's own request would be in the way
        ScreenScraperService::Request request;
        request.kind = ScreenScraperService::Request::Kind::Refresh;
        request.systemKey = target.systemKey;
        request.systemId = ScreenScraperNames::systemId(target.systemKey);
        request.searchTitle = ScreenScraperNames::searchTitle(target.name);
        request.titleKey = ScreenScraperNames::titleKey(target.name);
        request.romName = target.romName;
        request.region = context.preferences.screenScraperRegion();
        request.pictureRegion = regions::pictureRegion(path);
        request.infoKey = target.infoKey;
        request.wantInfo = info;
        request.wantVideo = video;
        if (cover) request.outPath = kCoverFile;
        if (screenshots) request.shotBase = kShotBase;
        request.storageLimitBytes = static_cast<long long>(context.preferences.screenScraperStorageLimitMb()) * 1024 * 1024;
        const ScreenScraperService::Reference reference = service.reference(path);
        if (reference.none) {   // the user's: not at ScreenScraper, so nothing is asked
            for (std::string *r : {&info_, &video_, &cover_, &screenshots_}) r->clear();
            info_ = info ? "no_match" : "";
            video_ = video ? "no_match" : "";
            cover_ = cover ? "no_match" : coverKept ? "kept" : "";
            screenshots_ = screenshots ? "no_match" : "";
            running_ = false;
            report(true, "This game is marked as not being at ScreenScraper");
            body = "{\"phase\":\"running\",\"results\":[]}";
            return 202;
        }
        request.use(reference);
        service.requestKept(request);
        report(false, std::string());
    } else {
        running_ = false;
        report(true, std::string());
    }
    body = "{\"phase\":\"running\",\"results\":[]}";
    return 202;
}

bool GameRefreshJob::step(Context &context, AppLibraryAdapter &adapter) {
    const ScreenScraperService::Snapshot snapshot = context.preview.service().keptSnapshot();
    const bool done = snapshot.phase == ScreenScraperService::Phase::Ready || snapshot.phase == ScreenScraperService::Phase::Failed;
    info_ = nameOf(snapshot.info);
    video_ = nameOf(snapshot.video);
    if (!done) {
        report(false, std::string());
        return false;
    }
    // The pictures count as found once they are where the screens read them.
    std::string detail = snapshot.message;
    if (snapshot.cover != Result::NotAsked) {
        cover_ = nameOf(snapshot.cover);
        if (snapshot.cover == Result::Found) {
            patsgui::GameRef ref;
            ref.system = system_;
            ref.id = target_.gamePath;
            if (!adapter.setBoxartFromFile(ref, kCoverFile, "screenscraper", snapshot.imageRegion, false)) {
                cover_ = "unavailable";
                detail = "The cover could not be saved";
            }
        }
    }
    if (snapshot.screenshots != Result::NotAsked) {
        screenshots_ = nameOf(snapshot.screenshots);
        if (snapshot.screenshots == Result::Found && !adapter.setScreenshotsFromFiles(target_, snapshot.shots)) {
            screenshots_ = "unavailable";
            detail = "The screenshots could not be saved";
        }
    }
    removeTemporary();
    running_ = false;
    context.preview.stop();   // reads the game's reference, information and video again
    adapter.gameDataChanged();
    report(true, detail);
    return true;
}

void GameRefreshJob::report(bool done, const std::string &detail) {
    bool failed = false;
    for (const std::string *r : {&info_, &video_, &cover_, &screenshots_})
        failed = failed || *r == "refused" || *r == "allowance_used_up" || *r == "unavailable";
    api::JsonWriter j;
    j.beginObject().key("phase").value(!done ? "running" : failed ? "failed" : "done").key("results").beginArray();
    const std::pair<const char *, const std::string *> kinds[] = {{"info", &info_}, {"video", &video_}, {"cover", &cover_}, {"screenshots", &screenshots_}};
    for (const auto &kind : kinds)
        if (!kind.second->empty())
            j.beginObject().key("source").value("screenscraper").key("data").value(kind.first).key("result").value(*kind.second).endObject();
    j.endArray();
    if (!detail.empty()) j.key("detail").value(detail);
    j.endObject();
    if (j.str() == written_) return;
    written_ = j.str();
    api::writeRefreshState(api::kInboxDir, entryId_, written_);
}
