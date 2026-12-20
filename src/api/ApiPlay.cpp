#include <algorithm>
#include <cctype>
#include <ctime>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"

// POST /games/{systemId}/{gameId}/launch and POST /mister/menu. A game is not started here: the request goes to the menu GUI, which starts it the way it
// starts every game (see LaunchInbox.h). This file checks who may ask, finds the game and the version, and turns the outcome into the answer.

namespace api {
namespace {

std::vector<std::string> parts(const std::string &path) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i <= path.size()) {
        const size_t slash = path.find('/', i);
        const size_t end = slash == std::string::npos ? path.size() : slash;
        if (end > i) out.push_back(path.substr(i, end - i));
        if (slash == std::string::npos) break;
        i = slash + 1;
    }
    return out;
}

// A ROM version with an MSU-1 patch ("MSU1", "MSU-1", "MSU 1" in its name): preferred wherever a version is chosen for the user. The GUI has the same rule (app/Library.h).
bool isMsuVersion(const std::string &text) {
    std::string lower;
    for (char c : text) lower += char(std::tolower(static_cast<unsigned char>(c)));
    size_t at = lower.find("msu");
    while (at != std::string::npos) {
        size_t next = at + 3;
        if (next < lower.size() && (lower[next] == '-' || lower[next] == ' ' || lower[next] == '_')) ++next;
        if (next < lower.size() && lower[next] == '1') return true;
        at = lower.find("msu", at + 1);
    }
    return false;
}

Response okJson(int status, const JsonWriter &j) {
    Response r;
    r.status = status;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

Response needsVersion(const LibGame &game) {
    JsonWriter j;
    j.beginObject().key("type").value("about:blank").key("title").value("This game has several versions").key("status").value(409).key("code").value("needs_version")
        .key("detail").value("Send the call again with versionId.").key("versions").beginArray();
    if (game.versions.empty()) j.beginObject().key("id").value(versionIdOf(game.path)).key("label").value("Standard").endObject();
    for (const LibVersion &v : game.versions) j.beginObject().key("id").value(versionIdOf(v.path)).key("label").value(v.label).endObject();
    j.endArray().endObject();
    Response r = okJson(409, j);
    r.contentType = "application/problem+json";
    return r;
}

}  // namespace

bool Api::mayWrite(Response &out, bool refuseInKiosk, StatusSnapshot &status) {
    if (!config().allowControl) {
        out = problem(403, "forbidden_read_only", "Allow control is off", "Turn on Allow control in Settings > System > API to let programs change things.");
        return false;
    }
    status = source_ ? source_->read() : StatusSnapshot();
    if (refuseInKiosk && status.kiosk) {
        out = problem(403, "kiosk_locked", "Kiosk mode is on", "Kiosk mode keeps this from being done from outside.");
        return false;
    }
    return true;
}

bool Api::playRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    const bool launch = p.size() == 6 && p[2] == "games" && p[5] == "launch";
    const bool menu = p.size() == 4 && p[2] == "mister" && p[3] == "menu";
    if (p.size() < 4 || p[0] != "api" || p[1] != "v1" || !(launch || menu)) return false;

    if (request.method != "POST") {
        out = problem(405, "invalid_request", "This address only answers POST");
        out.headers.push_back({"Allow", "POST"});
        return true;
    }
    if (!play_ || (launch && !library_)) { out = problem(404, "not_found", "There is nothing here"); return true; }
    StatusSnapshot status;
    if (!mayWrite(out, true, status)) return true;

    if (menu) {
        std::string error;
        if (!play_->returnToMenu(error)) { out = problem(502, "launch_failed", "The menu could not be loaded", error); return true; }
        JsonWriter j;
        j.beginObject().key("requested").value(true).endObject();
        out = okJson(202, j);
        return true;
    }

    if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is using the drive"); return true; }

    // The game.
    const std::vector<LibSystem> systems = library_->systems();
    const LibSystem *system = nullptr;
    for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3]) system = &s;
    if (!system) { out = problem(404, "not_found", "There is no such system"); return true; }
    LibGame game;
    bool found = false;
    for (LibGame &g : library_->gamesOf(system->name)) if (gameIdOf(g.path) == p[4]) { game = std::move(g); found = true; break; }
    if (!found) { out = problem(404, "not_found", "There is no such game"); return true; }

    // The version: the one named, else the MSU-1 one, else the one played last; with several and none of these the caller must choose.
    std::vector<LibVersion> versions = game.versions;
    if (versions.empty()) versions.push_back({game.path, "Standard"});
    std::string versionPath;
    if (!request.body.empty()) {
        JsonValue body;
        std::string error;
        if (!parseJson(request.body, body, error) || !body.isObject()) { out = problem(400, "invalid_request", "The request is not valid", "The body must be a JSON object."); return true; }
        const std::string wanted = body["versionId"].asString();
        if (!wanted.empty()) {
            for (const LibVersion &v : versions) if (versionIdOf(v.path) == wanted) versionPath = v.path;
            if (versionPath.empty()) { out = problem(400, "invalid_request", "The request is not valid", "versionId is not one of the game's versions."); return true; }
        }
    }
    if (versionPath.empty() && versions.size() == 1) versionPath = versions[0].path;
    if (versionPath.empty()) {
        for (const LibVersion &v : versions) if (isMsuVersion(v.path)) { versionPath = v.path; break; }
    }
    if (versionPath.empty()) {
        std::vector<std::string> paths;
        for (const LibVersion &v : versions) paths.push_back(v.path);
        versionPath = library_->recentVersion(system->name, game.title, paths);
    }
    if (versionPath.empty()) { out = needsVersion(game); return true; }

    LaunchRequest request2;
    request2.id = std::to_string(static_cast<long long>(std::time(nullptr))) + "-" + std::to_string(static_cast<long long>(reinterpret_cast<uintptr_t>(&game) & 0xffff));
    request2.system = system->name;
    request2.game = game.path;
    request2.version = versionPath;
    request2.title = game.title;
    request2.time = long(std::time(nullptr));
    const PlayOutcome outcome = play_->launch(request2, status.guiShowing, status.coreName != "MENU");
    switch (outcome.kind) {
        case PlayOutcome::Started:
        case PlayOutcome::Queued: {
            JsonWriter j;
            j.beginObject().key("started").value(true);
            if (outcome.kind == PlayOutcome::Queued) j.key("queued").value(true);
            j.key("versionId").value(versionIdOf(versionPath)).endObject();
            out = okJson(202, j);
            return true;
        }
        case PlayOutcome::NeedsVersion: out = needsVersion(game); return true;
        case PlayOutcome::GuiBusy: out = problem(409, "gui_busy", "The menu did not take the request in time", "Try again in a moment."); return true;
        case PlayOutcome::Failed: break;
    }
    out = problem(502, "launch_failed", "The game could not be started", outcome.error);
    return true;
}

}  // namespace api
