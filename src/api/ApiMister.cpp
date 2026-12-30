#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"
#include "api/MisterFacts.h"

// GET /mister (facts about the device), GET /gui (the GUI's version and what is set up). /mister/menu belongs to ApiPlay.cpp. There is no
// reboot over the API: the restart left the MiSTer hanging (owner, 2026-12-30).

namespace api {
namespace {

Response jsonOk(const JsonWriter &j, int status = 200) {
    Response r;
    r.status = status;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

}  // namespace

bool Api::misterRoute(const Request &request, Response &out) {
    const bool mister = request.path == "/api/v1/mister", gui = request.path == "/api/v1/gui";
    if (!mister && !gui) return false;
    if (request.method != "GET") {
        out = problem(405, "invalid_request", "This address only answers GET");
        out.headers.push_back({"Allow", "GET"});
        return true;
    }
    if (!facts_) { out = problem(404, "not_found", "There is nothing here"); return true; }

    if (mister) {
        const MisterFacts f = facts_->mister();
        JsonWriter j;
        j.beginObject().key("hostname").value(f.hostname).key("addresses").beginArray();
        for (const std::string &a : f.addresses) j.value(a);
        j.endArray().key("uptimeSeconds").value(f.uptimeSeconds);
        if (!f.mainVersion.empty()) j.key("mainVersion").value(f.mainVersion);
        j.key("memory").beginObject().key("totalBytes").value((long long)(f.memoryTotal)).key("freeBytes").value((long long)(f.memoryFree)).endObject();
        j.key("storage").beginArray();
        for (const StorageFact &s : f.storage) j.beginObject().key("name").value(s.name).key("totalBytes").value((long long)(s.totalBytes)).key("freeBytes").value((long long)(s.freeBytes)).endObject();
        j.endArray().key("facts").beginArray();
        for (const auto &fact : f.facts) j.beginObject().key("label").value(fact.first).key("value").value(fact.second).endObject();
        j.endArray().endObject();
        out = jsonOk(j);
        return true;
    }

    // /gui
    const GuiFeatures features = facts_->features();
    const StatusSnapshot status = source_ ? source_->read() : StatusSnapshot();
    JsonWriter j;
    j.beginObject().key("version").value(settings_.version).key("apiVersion").value("1").key("pinnedVersion");
    if (features.pinnedVersion.empty()) j.null(); else j.value(features.pinnedVersion);
    if (library_) {
        long files = 0, systems = 0;
        for (const LibSystem &s : library_->systems()) { files += s.gameCount; ++systems; }
        j.key("library").beginObject().key("systems").value(systems).key("games").value(files).key("gameInfoAvailable").value(library_->gameInfoAvailable()).endObject();
    }
    j.key("features").beginObject().key("theGamesDb").value(features.theGamesDb).key("screenScraper").value(features.screenScraper)
        .key("retroAchievements").value(features.retroAchievements).key("discDrive").value(features.discDrive).key("kiosk").value(status.kiosk).endObject().endObject();
    out = jsonOk(j);
    return true;
}

}  // namespace api
