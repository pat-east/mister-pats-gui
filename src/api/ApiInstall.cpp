#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <sys/stat.h>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/GuiCall.h"
#include "api/ApiLibrary.h"
#include "api/Bios.h"
#include "api/Events.h"
#include "api/GameFiles.h"
#include "api/InstallSource.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"
#include "api/PlaylistStore.h"
#include "api/Uploads.h"

// Storage, uploads, rename and delete of games, BIOS files and the event stream (docs/API.md, "Installing, renaming and deleting games", "BIOS files",
// "Events"). The file work is in Uploads.cpp, GameFiles.cpp and Bios.cpp; this file checks who may ask, finds the game and turns outcomes into answers.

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

Response okJson(int status, const JsonWriter &j) {
    Response r;
    r.status = status;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

Response bad(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

Response methodNot(const char *allow) {
    Response r = Api::problem(405, "invalid_request", std::string("This address only answers ") + allow);
    r.headers.push_back({"Allow", allow});
    return r;
}

// A refusal of the file layer: the problem document, with its extra members (an offset, the space needed).
Response refusal(const Outcome &o) {
    Response r = Api::problem(o.status, o.code, o.title, o.detail);
    if (!o.extra.empty() && !r.body.empty() && r.body.back() == '}') r.body = r.body.substr(0, r.body.size() - 1) + "," + o.extra + "}";
    if (o.status != 413 && o.status != 404) r.headers.push_back({"Connection", "close"});   // the part's body may be unread
    return r;
}

const std::string *param(const Request &r, const char *name) {
    const auto it = r.query.find(name);
    return it == r.query.end() ? nullptr : &it->second;
}

bool confirmed(const Request &r) {
    const std::string *c = param(r, "confirm");
    return c && *c == "true";
}

void writeStorage(JsonWriter &j, const StorageInfo &s) {
    j.beginObject().key("id").value(s.id).key("name").value(s.name).key("kind").value(s.kind).key("writable").value(s.writable)
        .key("freeBytes").value((long long)s.freeBytes).key("totalBytes").value((long long)s.totalBytes).endObject();
}

}  // namespace

void Api::setInstall(std::shared_ptr<InstallSource> install) {
    install_ = std::move(install);
    bios_ = std::make_shared<BiosService>(install_, settings_.biosCatalog, settings_.biosBackupDir);
    uploads_ = std::make_shared<UploadManager>(install_, bios_, settings_.uploadDir, nullptr);
    uploads_->onChanged = [this] {
        if (library_) library_->invalidate();
        if (settings_.onDataChanged) settings_.onDataChanged();
    };
}

bool Api::mayManage(Response &out, bool refuseInKiosk, StatusSnapshot &status) {
    if (!config().allowManageGames) {
        out = problem(403, "forbidden_read_only", "Allow managing games is off", "Turn on Allow managing games in Settings > System > API to let programs install, rename and delete game files.");
        return false;
    }
    status = source_ ? source_->read() : StatusSnapshot();
    if (refuseInKiosk && status.kiosk) {
        out = problem(403, "kiosk_locked", "Kiosk mode is on", "Kiosk mode keeps this from being done from outside.");
        return false;
    }
    return true;
}

namespace {

void writeUpload(JsonWriter &j, const UploadInfo &u, LibrarySource *library) {
    j.beginObject().key("id").value(u.id).key("phase").value(u.phase).key("kind").value(u.kind);
    if (!u.systemName.empty()) j.key("systemId").value(systemIdOf(u.systemName));
    j.key("storageId").value(u.storageId);
    if (u.kind == "bios") j.key("biosId").value(u.biosId); else j.key("biosId").null();
    if (!u.folder.empty()) j.key("folder").value(u.folder);
    j.key("name").value(u.name).key("sizeBytes").value((long long)u.sizeBytes).key("offset").value((long long)u.offset);
    if (u.phase == "done" && u.kind == "game") {
        const std::string path = library ? library->gamePathOf(u.systemName, u.gamePath) : u.gamePath;
        j.key("game").beginObject().key("systemId").value(systemIdOf(u.systemName)).key("gameId").value(gameIdOf(path)).endObject();
    } else {
        j.key("game").null();
    }
    if (!u.detail.empty()) j.key("detail").value(u.detail);
    j.endObject();
}

DeviceBusy busyOf(const StatusSnapshot &s) {
    DeviceBusy b;
    b.discBackup = s.discBackupRunning;
    b.scan = s.libraryScanRunning;
    b.coreRunning = s.coreName != "MENU";
    b.runningSystem = s.gameSystem;
    b.runningPath = b.coreRunning ? s.gamePath : std::string();
    return b;
}

}  // namespace

bool Api::installRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    if (p.size() < 3 || p[0] != "api" || p[1] != "v1") return false;
    const std::string &top = p[2];

    if (top == "games" && p.size() == 5 && (request.method == "PATCH" || request.method == "DELETE")) return gameFilesRoute(p, request, out);
    if (top == "games" && p.size() >= 6 && p[5] == "files") return gameDownloadRoute(p, request, out);
    if (top == "bios") return biosRoute(p, request, out);

    if (top == "events") {
        if (p.size() != 3) return false;
        if (request.method != "GET") { out = methodNot("GET"); return true; }
        std::shared_ptr<EventSubscription> sub = hub_->subscribe();
        if (!sub) { out = problem(429, "too_many", "Two event streams are open already", "Close one and try again."); return true; }
        out = Response();
        out.contentType = "text/event-stream";
        out.events = sub;
        out.headers.push_back({"Cache-Control", "no-store"});
        out.headers.push_back({"X-Accel-Buffering", "no"});
        return true;
    }

    if (top == "storage") {
        if (p.size() != 3) return false;
        if (!install_) { out = problem(404, "not_found", "There is nothing here"); return true; }
        if (request.method != "GET") { out = methodNot("GET"); return true; }
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        for (const StorageInfo &s : install_->storages()) writeStorage(j, s);
        j.endArray().endObject();
        out = okJson(200, j);
        return true;
    }

    if (top != "uploads") return false;
    if (p.size() > 4) return false;
    if (!install_ || !uploads_) { out = problem(404, "not_found", "There is nothing here"); return true; }
    LibrarySource *library = library_.get();

    if (p.size() == 3) {
        if (request.method == "GET") {
            JsonWriter j;
            j.beginObject().key("items").beginArray();
            for (const UploadInfo &u : uploads_->list()) writeUpload(j, u, library);
            j.endArray().endObject();
            out = okJson(200, j);
            return true;
        }
        if (request.method != "POST") { out = methodNot("GET, POST"); return true; }
        StatusSnapshot status;
        if (!mayManage(out, true, status)) return true;
        JsonValue body;
        std::string error;
        if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        UploadRequest q;
        q.kind = body["kind"].isString() ? body["kind"].asString() : "game";
        if (q.kind != "game" && q.kind != "bios") { out = bad("kind is game or bios."); return true; }
        if (!body["sizeBytes"].isNumber() || body["sizeBytes"].number < 1 || body["sizeBytes"].number > 1e13) { out = bad("sizeBytes is the whole file's size in bytes, at least 1."); return true; }
        q.sizeBytes = (long long)body["sizeBytes"].number;
        q.storageId = body["storageId"].asString();
        q.sha256 = body["sha256"].asString();
        q.replace = body["replace"].type == JsonValue::Type::Bool && body["replace"].boolean;
        q.acceptUnknown = body["acceptUnknown"].type == JsonValue::Type::Bool && body["acceptUnknown"].boolean;
        if (q.kind == "bios") {
            q.biosId = body["biosId"].asString();
            if (q.biosId.empty()) { out = bad("biosId is required for kind bios."); return true; }
        } else {
            q.systemName = body["systemId"].asString();   // the id; the manager resolves it
            q.folder = body["folder"].asString();
            q.name = body["name"].asString();
            if (q.systemName.empty() || q.storageId.empty() || q.name.empty()) { out = bad("systemId, storageId, name and sizeBytes are required."); return true; }
        }
        if (gui_ && status.guiShowing) {   // the GUI's own update downloads and replaces files: two jobs on the card at once help nobody
            int code = 0;
            std::string reply;
            if (gui_->call("update.get", "{}", 1500, code, reply) && code == 200) {
                JsonValue state;
                std::string why;
                if (parseJson(reply, state, why) && state.isObject() && state["phase"].isString()) {
                    const std::string phase = state["phase"].asString();
                    if (phase == "downloading" || phase == "verifying" || phase == "installing") {
                        out = problem(409, "busy", "The GUI is updating itself", "Try again when the update has finished.");
                        return true;
                    }
                }
            }
        }
        UploadInfo info;
        const Outcome o = uploads_->create(q, busyOf(status), info);
        if (!o.ok()) { out = refusal(o); return true; }
        JsonWriter j;
        writeUpload(j, info, library);
        out = okJson(201, j);
        out.headers.push_back({"Location", "/api/v1/uploads/" + info.id});
        return true;
    }

    const std::string &id = p[3];
    if (request.method == "GET" || request.method == "HEAD") {
        UploadInfo info;
        if (!uploads_->get(id, info)) { out = problem(404, "not_found", "There is no such upload"); return true; }
        JsonWriter j;
        writeUpload(j, info, library);
        out = okJson(200, j);
        out.headers.push_back({"Upload-Offset", std::to_string(info.offset)});
        out.headers.push_back({"Upload-Length", std::to_string(info.sizeBytes)});
        return true;
    }
    if (request.method == "DELETE") {
        StatusSnapshot status;
        if (!mayManage(out, false, status)) return true;
        const int r = uploads_->cancel(id);
        if (r == 1) out = problem(404, "not_found", "There is no such upload");
        else if (r == 2) out = problem(409, "busy", "A part of this upload is being received", "Try again in a moment.");
        else { out = Response(); out.status = 204; if (hub_) hub_->publish("uploads", "{}"); }
        return true;
    }
    if (request.method != "PATCH") { out = methodNot("GET, HEAD, PATCH, DELETE"); return true; }

    StatusSnapshot status;
    if (!mayManage(out, true, status)) { out.headers.push_back({"Connection", "close"}); return true; }
    UploadInfo existing;
    if (!uploads_->get(id, existing)) { out = problem(404, "not_found", "There is no such upload"); out.headers.push_back({"Connection", "close"}); return true; }
    char *end = nullptr;
    const long long offset = std::strtoll(request.uploadOffset.c_str(), &end, 10);
    if (request.uploadOffset.empty() || *end != '\0' || offset < 0) { out = bad("Upload-Offset is missing or not a number."); out.headers.push_back({"Connection", "close"}); return true; }
    if (!request.stream) { out = bad("The part has no body."); return true; }
    UploadInfo info;
    const Outcome o = uploads_->receive(id, offset, request.contentLength, busyOf(status).coreRunning, request.stream, info);
    if (!o.ok()) { out = refusal(o); return true; }
    JsonWriter j;
    writeUpload(j, info, library);
    out = okJson(200, j);
    out.headers.push_back({"Upload-Offset", std::to_string(info.offset)});
    if (info.phase == "done" && hub_) hub_->publish("uploads", "{}");
    return true;
}

// GET /games/{system}/{game}/files lists the game's files; GET .../files/content?name=... sends one (owner decision 2026-12-28: the user gets their own
// files back). Behind Allow managing games; names only, never a path of the card.
bool Api::gameDownloadRoute(const std::vector<std::string> &p, const Request &request, Response &out) {
    const bool content = p.size() == 7 && p[6] == "content";
    if (!library_ || (p.size() != 6 && !content)) { out = problem(404, "not_found", "There is nothing here"); return true; }
    if (request.method != "GET") { out = methodNot("GET"); return true; }
    StatusSnapshot status;
    if (!mayManage(out, true, status)) return true;

    const std::vector<LibSystem> systems = library_->systems();
    const LibSystem *system = nullptr;
    for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3]) system = &s;
    if (!system) { out = problem(404, "not_found", "There is no such system"); return true; }
    LibGame game;
    bool found = false;
    for (LibGame &g : library_->gamesOf(system->name)) if (isGameId(g.path, p[4])) { game = std::move(g); found = true; break; }
    if (!found) { out = problem(404, "not_found", "There is no such game"); return true; }

    std::vector<LibVersion> versions = game.versions;
    if (versions.empty()) versions.push_back({game.path, "Standard"});
    if (const std::string *wanted = param(request, "versionId")) {
        std::vector<LibVersion> one;
        for (const LibVersion &v : versions) if (isVersionId(v.path, *wanted)) one.push_back(v);
        if (one.empty()) { out = bad("versionId is not one of the game's versions."); return true; }
        versions = one;
    }

    if (!content) {
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        for (const LibVersion &v : versions)
            for (const std::string &file : gameFileList(v.path)) {
                struct stat st {};
                if (stat(file.c_str(), &st) != 0) continue;
                j.beginObject().key("versionId").value(versionIdOf(v.path)).key("name").value(baseName(file)).key("sizeBytes").value((long long)st.st_size).endObject();
            }
        j.endArray().endObject();
        out = okJson(200, j);
        return true;
    }

    const std::string *name = param(request, "name");
    if (!name) { out = bad("name is required (see the file list)."); return true; }
    // Only a name the list holds is opened, so no path can be made up.
    for (const LibVersion &v : versions)
        for (const std::string &file : gameFileList(v.path)) {
            if (baseName(file) != *name) continue;
            struct stat st {};
            if (stat(file.c_str(), &st) != 0) break;
            // The web server counts a download's ranges in 32 bit: a larger file is refused rather than sent wrong.
            if ((long long)st.st_size > 0x7fffffffLL) { out = problem(413, "too_large", "This file cannot be downloaded", "Files of 2 GB or more are not offered for download."); return true; }
            if (downloading_->exchange(true)) { out = problem(429, "too_many", "A download is running already", "Fetch one file at a time."); return true; }
            out = Response();
            out.contentType = "application/octet-stream";
            out.filePath = file;
            out.fileSize = (long long)st.st_size;
            const std::shared_ptr<std::atomic<bool>> busy = downloading_;
            out.fileHold = std::shared_ptr<void>(nullptr, [busy](void *) { busy->store(false); });
            out.headers.push_back({"Cache-Control", "no-store"});
            out.headers.push_back({"X-Content-Type-Options", "nosniff"});
            return true;
        }
    out = problem(404, "not_found", "The game has no file of that name");
    return true;
}

bool Api::gameFilesRoute(const std::vector<std::string> &p, const Request &request, Response &out) {
    if (!library_ || !install_) { out = problem(404, "not_found", "There is nothing here"); return true; }
    StatusSnapshot status;
    if (!mayManage(out, true, status)) return true;

    const std::vector<LibSystem> systems = library_->systems();
    const LibSystem *system = nullptr;
    for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3]) system = &s;
    if (!system) { out = problem(404, "not_found", "There is no such system"); return true; }
    LibGame game;
    bool found = false;
    for (LibGame &g : library_->gamesOf(system->name)) if (isGameId(g.path, p[4])) { game = std::move(g); found = true; break; }
    if (!found) { out = problem(404, "not_found", "There is no such game"); return true; }
    if (system->arcade) { out = bad("Arcade games are sets of files that belong together; rename or delete them on the card."); return true; }

    std::vector<LibVersion> versions = game.versions;
    if (versions.empty()) versions.push_back({game.path, "Standard"});

    // Busy: the game runs, or another job uses the device.
    const bool running = status.coreName != "MENU" && !status.gamePath.empty();
    bool inUse = status.discBackupRunning || status.libraryScanRunning || (uploads_ && uploads_->running());
    for (const LibVersion &v : versions) if (running && v.path == status.gamePath) inUse = true;
    if (inUse) { out = problem(409, "in_use", "The game or the device is in use", "A game runs, or a disc backup, scan or upload is using the device."); return true; }

    JsonValue body;
    std::string versionId;
    std::string newName;
    if (request.method == "PATCH") {
        std::string error;
        if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        versionId = body["versionId"].asString();
        newName = body["name"].asString();
        if (!body["name"].isString()) { out = bad("name is required."); return true; }
    } else {
        if (const std::string *v = param(request, "versionId")) versionId = *v;
        if (!confirmed(request)) { out = bad("confirm=true is required: deleting game files cannot be undone."); return true; }
    }
    std::vector<LibVersion> chosen;
    if (!versionId.empty()) {
        for (const LibVersion &v : versions) if (isVersionId(v.path, versionId)) chosen.push_back(v);
        if (chosen.empty()) { out = bad("versionId is not one of the game's versions."); return true; }
    } else if (request.method == "PATCH") {
        if (versions.size() != 1) {
            JsonWriter j;
            j.beginObject().key("type").value("about:blank").key("title").value("This game has several versions").key("status").value(409).key("code").value("needs_version")
                .key("detail").value("Send the call again with versionId.").key("versions").beginArray();
            for (const LibVersion &v : versions) j.beginObject().key("id").value(versionIdOf(v.path)).key("label").value(v.label).endObject();
            j.endArray().endObject();
            out = okJson(409, j);
            out.contentType = "application/problem+json";
            return true;
        }
        chosen = versions;
    } else {
        chosen = versions;
    }

    // A ROM inside an archive cannot be renamed or deleted: the archive, with its other games, would have to be rewritten.
    for (const LibVersion &v : chosen)
        if (insideArchive(v.path)) {
            out = problem(409, "in_archive", "The game is inside an archive", "Its ROM is one of several in a zip file. Change the zip on the card and scan the library.");
            return true;
        }

    if (request.method == "PATCH") {
        const std::string oldPath = chosen[0].path;
        std::string newPath;
        switch (renameGameFile(oldPath, newName, newPath)) {
            case FileResult::Ok: break;
            case FileResult::Invalid: out = bad("name is not a plain file name (no slash, no leading dot, no characters a FAT card cannot take)."); return true;
            case FileResult::Exists: out = problem(409, "exists", "A file with this name is there already"); return true;
            case FileResult::NotFound: out = problem(404, "not_found", "The game's file is not on the card any more"); return true;
            case FileResult::Failed: out = problem(500, "internal", "The file could not be renamed"); return true;
        }
        const std::string title = install_->titleOf(system->name, newPath);
        if (newPath != oldPath) {
            install_->gameRemoved(system->name, oldPath);
            install_->gameAdded(system->name, newPath);
            install_->gameMoved(system->name, oldPath, newPath, title);
            if (playlists_) playlists_->pathMoved(system->name, oldPath, newPath, title);
        }
        library_->invalidate();
        if (settings_.onDataChanged) settings_.onDataChanged();
        LibGame renamed;
        renamed.path = newPath;
        renamed.title = title;
        for (const LibGame &g : library_->gamesOf(system->name)) {
            bool match = g.path == newPath;
            for (const LibVersion &v : g.versions) match = match || v.path == newPath;
            if (match) { renamed = g; break; }
        }
        const std::vector<std::string> fav = library_->favoritePaths();
        JsonWriter j;
        writeGameJson(j, *system, renamed, std::set<std::string>(fav.begin(), fav.end()));
        out = okJson(200, j);
        return true;
    }

    std::vector<std::string> gone;
    for (const LibVersion &v : chosen) {
        std::vector<std::string> removed;
        const FileResult r = deleteGameFiles(v.path, removed);
        if (r == FileResult::Failed || r == FileResult::Invalid) { out = problem(500, "internal", "A file could not be deleted", "Some files may be gone already."); }
        if (r == FileResult::Ok || r == FileResult::NotFound) { install_->gameRemoved(system->name, v.path); gone.push_back(v.path); }
        if (out.status >= 400) break;
    }
    if (!gone.empty()) {
        if (playlists_) playlists_->pathsGone(gone);
        library_->invalidate();
        if (settings_.onDataChanged) settings_.onDataChanged();
    }
    if (out.status >= 400) return true;
    out = Response();
    out.status = 204;
    out.headers.push_back({"Cache-Control", "no-store"});
    return true;
}

bool Api::biosRoute(const std::vector<std::string> &p, const Request &request, Response &out) {
    if (p.size() < 3 || p.size() > 4) return false;
    if (!bios_ || !install_) { out = problem(404, "not_found", "There is nothing here"); return true; }

    if (p.size() == 4 && p[3] == "check") {
        if (request.method == "GET") {
            const BiosCheckState s = bios_->checkState();
            JsonWriter j;
            j.beginObject().key("phase").value(s.phase).key("checked").value(s.checked).key("total").value(s.total).endObject();
            out = okJson(200, j);
            return true;
        }
        if (request.method != "POST") { out = methodNot("GET, POST"); return true; }
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        if (!bios_->startCheck()) { out = problem(409, "busy", "A check is running already"); return true; }
        JsonWriter j;
        j.beginObject().key("phase").value("running").endObject();
        out = okJson(202, j);
        return true;
    }

    auto writeEntry = [&](JsonWriter &j, const BiosCatalogEntry &e, const BiosStatus &s, bool detail) {
        j.beginObject().key("id").value(e.id).key("systemId").value(systemIdOf(e.systemName)).key("name").value(e.name).key("folder").value(e.folder)
            .key("description").value(e.description).key("hint").value(BiosService::hintFor(e, s.state)).key("required").value(e.required)
            .key("status").value(s.state);
        if (s.matched.empty()) j.key("matched").null(); else j.key("matched").value(s.matched);
        j.key("sizeBytes").value((long long)s.size);
        if (s.storageId.empty()) j.key("storageId").null(); else j.key("storageId").value(s.storageId);
        if (detail) {
            j.key("versions").beginArray();
            for (const BiosVersion &v : e.versions) j.beginObject().key("label").value(v.label).key("sizeBytes").value((long long)v.size).key("md5").value(v.md5).endObject();
            j.endArray().key("slots").beginArray();
            for (const std::string &slot : bios_->slots(e)) j.value(slot);
            j.endArray();
        }
        j.endObject();
    };

    if (p.size() == 3) {
        if (request.method != "GET") { out = methodNot("GET"); return true; }
        std::string wantSystem, wantStatus;
        if (const std::string *s = param(request, "systemId")) wantSystem = *s;
        if (const std::string *s = param(request, "status")) wantStatus = *s;
        bool onlyRequired = false;
        if (const std::string *s = param(request, "required")) {
            if (*s == "true") onlyRequired = true; else if (*s != "false") { out = bad("required must be true or false."); return true; }
        }
        static const char *const kStates[] = {"ok", "missing", "unknownVersion", "wrongSize", "unreadable", "problem"};
        if (!wantStatus.empty() && std::find_if(std::begin(kStates), std::end(kStates), [&](const char *s) { return wantStatus == s; }) == std::end(kStates)) { out = bad("status is ok, missing, unknownVersion, wrongSize, unreadable or problem."); return true; }
        struct Count { long required = 0, ok = 0, missing = 0; };
        std::map<std::string, Count> counts;
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        for (const BiosCatalogEntry &e : bios_->entries()) {
            const std::string sid = systemIdOf(e.systemName);
            if (!wantSystem.empty() && sid != wantSystem) continue;
            const BiosStatus s = bios_->statusOf(e);
            Count &c = counts[sid];
            if (e.required) ++c.required;
            if (s.state == "ok") ++c.ok;
            if (s.state == "missing" && e.required) ++c.missing;
            if (onlyRequired && !e.required) continue;
            if (!wantStatus.empty() && !(wantStatus == "problem" ? s.state != "ok" : s.state == wantStatus)) continue;
            writeEntry(j, e, s, false);
        }
        j.endArray().key("systems").beginArray();
        for (const auto &c : counts) j.beginObject().key("systemId").value(c.first).key("required").value(c.second.required).key("ok").value(c.second.ok).key("missing").value(c.second.missing).endObject();
        j.endArray().endObject();
        out = okJson(200, j);
        return true;
    }

    BiosCatalogEntry entry;
    if (!bios_->find(p[3], entry)) { out = problem(404, "not_found", "There is no such BIOS entry"); return true; }
    if (request.method == "GET") {
        JsonWriter j;
        writeEntry(j, entry, bios_->statusOf(entry), true);
        out = okJson(200, j);
        return true;
    }
    if (request.method != "DELETE") { out = methodNot("GET, DELETE"); return true; }
    StatusSnapshot status;
    if (!mayManage(out, true, status)) return true;
    if (!confirmed(request)) { out = bad("confirm=true is required."); return true; }
    if (uploads_ && uploads_->running()) { out = problem(409, "busy", "An upload is running"); return true; }
    std::string error;
    if (bios_->statusOf(entry).path.empty()) { out = problem(404, "not_found", "The BIOS file is not there"); return true; }
    if (!bios_->removeFile(entry, error)) { out = problem(500, "internal", "The BIOS file was not deleted", error); return true; }
    out = Response();
    out.status = 204;
    if (hub_) hub_->publish("bios", "{}");
    return true;
}

void Api::pollEvents() {
    if (!hub_ || hub_->subscribers() == 0) { lastStatus_.clear(); return; }
    ++pollCount_;
    auto internalGet = [&](const std::string &path, std::string &body) {
        Request origin;
        origin.host = "127.0.0.1";
        origin.remote = "127.0.0.1";
        const Response r = internal("GET", path, {}, std::string(), origin);
        if (r.status >= 400) return false;
        body = r.body;
        return true;
    };
    const Response s = status();
    if (s.body != lastStatus_) {
        if (!lastStatus_.empty()) hub_->publish("status", s.body);
        lastStatus_ = s.body;
    }
    const StatusSnapshot snap = source_ ? source_->read() : StatusSnapshot();
    std::string body;
    if ((snap.libraryScanRunning || scanWas_) && internalGet("/api/v1/library/scan", body) && body != lastScan_) { lastScan_ = body; hub_->publish("scan", body); }
    scanWas_ = snap.libraryScanRunning;
    if ((snap.discBackupRunning || backupWas_) && internalGet("/api/v1/disc/backup", body) && body != lastBackup_) { lastBackup_ = body; hub_->publish("backup", body); }
    backupWas_ = snap.discBackupRunning;
    if (pollCount_ % 2 == 0 && playlists_) {
        std::string ids;
        for (const PlaylistMeta &m : playlists_->lists()) ids += m.id + ":" + std::to_string(m.count) + ";";
        if (ids != lastLists_) {
            if (!lastLists_.empty()) hub_->publish("playlists", "{}");
            lastLists_ = ids;
        }
    }
    if (uploads_) {
        std::string state;
        for (const UploadInfo &u : uploads_->list()) state += u.id + ":" + u.phase + ";";
        if (state != lastUploads_) { lastUploads_ = state; hub_->publish("uploads", "{}"); }
    }
}

}  // namespace api
