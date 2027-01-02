#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <random>
#include <sys/stat.h>
#include <unistd.h>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/Backup.h"
#include "api/GuiCall.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"
#include "api/PlaylistStore.h"

// What only the menu GUI can answer (GuiCall.h): the RetroAchievements of a game, and later the settings, the keys and the jobs. This file finds the game,
// asks the GUI and passes the answer on.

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

// File uploads (docs/API.md): a client sends a file in pieces and then names it (by its id) in a call that uses it, such as setting a game's box art. The pieces wait
// in the state directory (/tmp, gone after a reboot) as file-<id>-<size>.part.
constexpr long kFileMaxBytes = 4L * 1024 * 1024;
constexpr size_t kFileMaxOpen = 4;

struct FilePart {
    std::string path, id;
    long size = 0;       // the whole picture
    long have = 0;       // bytes stored so far
};

bool fileIdOk(const std::string &id) {
    if (id.size() != 16) return false;
    for (char c : id) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

// Every open part in the directory; parts older than an hour are removed on the way.
std::vector<FilePart> fileParts(const std::string &dir) {
    std::vector<FilePart> out;
    DIR *d = opendir(dir.c_str());
    if (!d) return out;
    while (const dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.size() < 28 || name.compare(0, 5, "file-") != 0 || name.compare(name.size() - 5, 5, ".part") != 0 || name[21] != '-') continue;
        FilePart part;
        part.id = name.substr(5, 16);
        part.size = std::atol(name.substr(22, name.size() - 27).c_str());
        part.path = dir + "/" + name;
        struct stat st;
        if (!fileIdOk(part.id) || part.size <= 0 || stat(part.path.c_str(), &st) != 0) continue;
        if (time(nullptr) - st.st_mtime > 3600) { remove(part.path.c_str()); continue; }
        part.have = long(st.st_size);
        out.push_back(part);
    }
    closedir(d);
    return out;
}

bool findFilePart(const std::string &dir, const std::string &id, FilePart &found) {
    if (!fileIdOk(id)) return false;
    for (const FilePart &p : fileParts(dir)) if (p.id == id) { found = p; return true; }
    return false;
}

void writeFilePart(JsonWriter &j, const FilePart &p) {
    j.beginObject().key("id").value(p.id).key("offset").value(p.have).key("sizeBytes").value(p.size).key("complete").value(p.have == p.size).endObject();
}

Response jsonOk(const JsonWriter &j) {
    Response r;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

}  // namespace

void writeJsonValue(JsonWriter &j, const JsonValue &v) {
    switch (v.type) {
        case JsonValue::Type::Null: j.null(); break;
        case JsonValue::Type::Bool: j.value(v.boolean); break;
        case JsonValue::Type::Number: j.value(long(v.number)); break;
        case JsonValue::Type::String: j.value(v.text); break;
        case JsonValue::Type::Array: j.beginArray(); for (const JsonValue &i : v.items) writeJsonValue(j, i); j.endArray(); break;
        case JsonValue::Type::Object: j.beginObject(); for (const auto &m : v.members) { j.key(m.first); writeJsonValue(j, m.second); } j.endObject(); break;
    }
}

void Api::askGui(const std::string &op, const std::string &argsJson, Response &out, int timeoutMs) {
    const StatusSnapshot status = source_ ? source_->read() : StatusSnapshot();
    if (!gui_) { out = problem(404, "not_found", "There is nothing here"); return; }
    if (!status.guiShowing) {
        out = problem(409, "gui_not_showing", "The menu GUI is not on screen", "A game is running. End it with return_to_menu first; then ask again.");
        return;
    }
    int code = 0;
    std::string body;
    if (!gui_->call(op, argsJson, timeoutMs, code, body)) {
        out = problem(409, "gui_busy", "The GUI did not answer in time", "Try again in a moment.");
        return;
    }
    out = Response();
    out.status = code;
    out.body = body;
    if (code >= 400) out.contentType = "application/problem+json";
    out.headers.push_back({"Cache-Control", "no-store"});
    out.headers.push_back({"X-Content-Type-Options", "nosniff"});
}

bool Api::arcadeVerdicts(std::set<std::string> &working, std::set<std::string> &broken, Response &error) {
    Response reply;
    askGui("arcade.verdicts", "{}", reply);
    if (reply.status != 200) { error = reply; return false; }
    JsonValue body;
    std::string why;
    if (!parseJson(reply.body, body, why) || !body.isObject()) { error = problem(502, "internal_error", "The GUI's answer could not be read"); return false; }
    if (!body["available"].boolean) {
        error = problem(409, "arcade_check_missing", "The arcade check has not run yet",
                        "Ask the user to start the check on the GUI's Arcade tab. It reads the drives, so it only runs when the user asks.");
        return false;
    }
    for (const JsonValue &v : body["working"].items) if (v.isString()) working.insert(v.asString());
    for (const JsonValue &v : body["broken"].items) if (v.isString()) broken.insert(v.asString());
    return true;
}

bool Api::playlistGames(const std::string &id, std::set<std::string> &paths, std::set<std::string> &systems, Response &error) {
    std::vector<PlaylistEntry> entries;
    if (!playlists_ || !playlists_->entries(id, entries)) { error = problem(404, "not_found", "There is no such list"); return false; }
    for (const PlaylistEntry &e : entries) { paths.insert(e.path); systems.insert(e.system); }
    return true;
}

// /gui/credentials: keys and logins of the online services. Listing which are set needs Allow control too (a key is private); a secret is only ever
// passed to the GUI and never read back, logged or put in an answer.
bool Api::credentialsRoute(const Request &request, const std::vector<std::string> &p, Response &out) {
    auto methodNot = [&](const char *allowed) {
        out = problem(405, "invalid_request", std::string("This address answers ") + allowed);
        out.headers.push_back({"Allow", allowed});
    };
    StatusSnapshot status;
    if (p.size() == 4) {
        if (request.method != "GET") { methodNot("GET"); return true; }
        if (!mayWrite(out, false, status)) return true;
        askGui("credentials.list", "{}", out);
        return true;
    }
    const std::string &provider = p[4];
    if (provider != "thegamesdb" && provider != "screenscraper" && provider != "retroachievements") { out = problem(404, "not_found", "There is no such service"); return true; }
    JsonWriter head;
    head.beginObject().key("provider").value(provider).endObject();
    const std::string noValues = head.str();
    if (p.size() == 5) {
        if (request.method == "PUT") {
            if (!mayWrite(out, true, status)) return true;
            JsonValue body;
            std::string error;
            if (request.body.size() > 4096 || !parseJson(request.body, body, error) || !body.isObject() || !body["values"].isObject()) {
                out = problem(400, "invalid_request", "The request is not valid", "Send {\"values\": {\"<field>\": \"<value>\"}}.");
                return true;
            }
            JsonWriter args;
            args.beginObject().key("provider").value(provider).key("values");
            writeJsonValue(args, body["values"]);
            args.endObject();
            askGui("credentials.put", args.str(), out);
            return true;
        }
        if (request.method == "DELETE") {
            if (!mayWrite(out, true, status)) return true;
            askGui("credentials.delete", noValues, out);
            return true;
        }
        methodNot("PUT, DELETE");
        return true;
    }
    if (p[5] != "check") { out = problem(404, "not_found", "There is nothing here"); return true; }
    if (request.method != "GET" && request.method != "POST") { methodNot("GET, POST"); return true; }
    if (!mayWrite(out, false, status)) return true;
    askGui(request.method == "GET" ? "credentials.check" : "credentials.checkstart", noValues, out);
    return true;
}

bool Api::guiRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    // The file upload: POST /files {sizeBytes, name?} opens one and answers its id, PATCH /files/{id}?offset=N adds a piece (raw bytes, at most 64 KB; the file
    // is complete when the last byte is there), GET reads how far it is (to resume), DELETE drops it. A call that uses the file names it: PUT /games/{uid}/artworks/boxart?fileId=...
    if (p.size() >= 3 && p.size() <= 4 && p[0] == "api" && p[1] == "v1" && p[2] == "files") {
        if (settings_.stageDir.empty()) return false;
        const std::string &dir = settings_.stageDir;
        StatusSnapshot status;
        if (p.size() == 3) {
            if (request.method != "POST") { out = problem(405, "invalid_request", "This address only answers POST"); out.headers.push_back({"Allow", "POST"}); return true; }
            if (!mayWrite(out, true, status)) return true;
            JsonValue body;
            std::string error;
            if (request.body.size() > 1024 || !parseJson(request.body, body, error) || !body.isObject() || !body["sizeBytes"].isNumber() || body["sizeBytes"].number < 1 || body["sizeBytes"].number > double(kFileMaxBytes)) {
                out = problem(400, "invalid_request", "The request is not valid", "Send {\"sizeBytes\": the file's size, 1 to 4194304}.");
                return true;
            }
            if (fileParts(dir).size() >= kFileMaxOpen) { out = problem(409, "busy", "Four file uploads are open already", "Finish or cancel one (DELETE /files/{id}); an open one is dropped after an hour."); return true; }
            std::random_device rd;
            char id[17];
            std::snprintf(id, sizeof id, "%08x%08x", unsigned(rd()), unsigned(rd()));
            FilePart part;
            part.id = id;
            part.size = long(body["sizeBytes"].number);
            part.path = dir + "/file-" + part.id + "-" + std::to_string(part.size) + ".part";
            FILE *f = fopen(part.path.c_str(), "wb");
            if (!f) { out = problem(500, "internal", "The upload could not be opened"); return true; }
            fclose(f);
            JsonWriter j;
            writeFilePart(j, part);
            out = jsonOk(j);
            out.status = 201;
            return true;
        }
        FilePart part;
        if (!findFilePart(dir, p[3], part)) { out = problem(404, "not_found", "There is no such file", "It was cancelled, finished, or dropped after an hour."); return true; }
        if (request.method == "GET") { JsonWriter j; writeFilePart(j, part); out = jsonOk(j); return true; }
        if (!mayWrite(out, true, status)) return true;
        if (request.method == "DELETE") { remove(part.path.c_str()); out = Response(); out.status = 204; return true; }
        if (request.method != "PATCH") { out = problem(405, "invalid_request", "This address answers GET, PATCH and DELETE"); out.headers.push_back({"Allow", "GET, PATCH, DELETE"}); return true; }
        const auto given = request.query.find("offset");
        char *end = nullptr;
        const long offset = given == request.query.end() ? -1 : std::strtol(given->second.c_str(), &end, 10);
        if (given == request.query.end() || given->second.empty() || *end != '\0' || offset < 0) { out = problem(400, "invalid_request", "The request is not valid", "Send ?offset=N, the number of bytes stored so far."); return true; }
        if (offset != part.have) {
            out = problem(409, "offset_mismatch", "The piece does not start where the upload stands", "The file holds " + std::to_string(part.have) + " bytes; send the next piece with offset=" + std::to_string(part.have) + ".");
            return true;
        }
        if (request.body.empty()) { out = problem(400, "invalid_request", "The piece is empty"); return true; }
        if (part.have + long(request.body.size()) > part.size) { out = problem(413, "too_large", "The piece goes past sizeBytes"); return true; }
        FILE *f = fopen(part.path.c_str(), "ab");
        const bool ok = f && fwrite(request.body.data(), 1, request.body.size(), f) == request.body.size();
        if (f) fclose(f);
        if (!ok) { out = problem(500, "internal", "The piece could not be stored"); return true; }
        part.have += long(request.body.size());
        JsonWriter j;
        writeFilePart(j, part);
        out = jsonOk(j);
        return true;
    }
    // PUT /games/{uid}/artworks/boxart: a picture becomes the game's box art: the raw PNG or JPEG as the body, or a finished file upload (?fileId=).
    if (p.size() == 6 && p[0] == "api" && p[1] == "v1" && p[2] == "games" && p[4] == "artworks" && p[5] == "boxart" && request.method == "PUT") {
        if (!library_ || !gui_ || settings_.stageDir.empty()) return false;
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        const size_t dot = p[3].find_last_of('.');
        const LibSystem *system = nullptr;
        const std::vector<LibSystem> systems = library_->systems();
        if (dot != std::string::npos) for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3].substr(0, dot)) { system = &s; break; }
        if (!system) { out = problem(404, "not_found", "There is no such game"); return true; }
        const LibGame *found = nullptr;
        const std::vector<LibGame> games = library_->gamesOf(system->name);
        for (const LibGame &game : games) if (isGameId(game.path, p[3].substr(dot + 1))) { found = &game; break; }
        if (!found) { out = problem(404, "not_found", "There is no such game"); return true; }
        const auto uploadId = request.query.find("fileId");
        std::string staged = settings_.stageDir + "/boxart-upload.img";
        std::string keep;   // a finished upload: its file is the picture, and is dropped once the GUI took it
        std::string head;
        if (uploadId != request.query.end()) {
            FilePart part;
            if (!findFilePart(settings_.stageDir, uploadId->second, part)) { out = problem(404, "not_found", "There is no such file"); return true; }
            if (part.have != part.size) { out = problem(409, "incomplete", "The file is not complete", "It holds " + std::to_string(part.have) + " of " + std::to_string(part.size) + " bytes; send the rest first."); return true; }
            staged = part.path;
            keep = part.path;
            if (FILE *f = fopen(staged.c_str(), "rb")) { char buffer[16]; head.assign(buffer, fread(buffer, 1, sizeof buffer, f)); fclose(f); }
        } else {
            head = request.body.substr(0, 16);
        }
        const bool png = head.size() > 8 && head.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0;
        const bool jpeg = head.size() > 4 && (unsigned char)head[0] == 0xff && (unsigned char)head[1] == 0xd8 && (unsigned char)head[2] == 0xff;
        if (!png && !jpeg) {
            out = problem(415, "unsupported_media", "The body is not a PNG or JPEG picture", "Send the picture file's bytes (at most 4 MB).");
            return true;
        }
        if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is under way", "Wait until it has finished."); return true; }
        if (keep.empty()) {
            FILE *f = fopen(staged.c_str(), "wb");
            const bool ok = f && fwrite(request.body.data(), 1, request.body.size(), f) == request.body.size();
            if (f) fclose(f);
            if (!ok) { remove(staged.c_str()); out = problem(500, "internal", "The picture could not be stored for the GUI"); return true; }
        }
        JsonWriter args;
        args.beginObject().key("system").value(system->name).key("game").value(found->path).key("file").value(staged).endObject();
        askGui("boxart.set", args.str(), out, 20000);
        if (keep.empty() || out.status == 200) remove(staged.c_str());   // a failed use leaves the file, so the client can try again
        return true;
    }
    if (p.size() == 3 && p[0] == "api" && p[1] == "v1" && p[2] == "profile") {
        if (request.method != "GET") {
            out = problem(405, "invalid_request", "This address only answers GET");
            out.headers.push_back({"Allow", "GET"});
            return true;
        }
        askGui("profile", "{}", out);
        return true;
    }
    if (p.size() == 6 && p[0] == "api" && p[1] == "v1" && p[2] == "games" && p[5] == "achievements") {
        const bool refresh = request.method == "POST";
        if (request.method != "GET" && !refresh) {
            out = problem(405, "invalid_request", "This address answers GET and POST");
            out.headers.push_back({"Allow", "GET, POST"});
            return true;
        }
        if (!library_) return false;
        const LibSystem *system = nullptr;
        const std::vector<LibSystem> systems = library_->systems();
        for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3]) { system = &s; break; }
        if (!system) { out = problem(404, "not_found", "There is no such system"); return true; }
        for (const LibGame &game : library_->gamesOf(system->name)) {
            if (!isGameId(game.path, p[4])) continue;
            std::string path = game.path;
            const auto wanted = request.query.find("versionId");
            if (wanted != request.query.end() && !wanted->second.empty()) {
                path.clear();
                if (isVersionId(game.path, wanted->second)) path = game.path;
                for (const LibVersion &v : game.versions) if (isVersionId(v.path, wanted->second)) path = v.path;
                if (path.empty()) { out = problem(404, "not_found", "The game has no such version"); return true; }
            }
            // While a game runs the GUI cannot look anything up: the service does it itself.
            const StatusSnapshot status = source_ ? source_->read() : StatusSnapshot();
            if (!status.guiShowing && settings_.achievements) {
                out = Response();
                out.body = settings_.achievements->answer(library_->raRom(system->name, path), refresh);
                out.headers.push_back({"Cache-Control", "no-store"});
                out.headers.push_back({"X-Content-Type-Options", "nosniff"});
            } else {
                JsonWriter args;
                args.beginObject().key("system").value(system->name).key("game").value(game.path).key("version").value(path == game.path ? std::string() : path)
                    .key("refresh").value(refresh).endObject();
                askGui("achievements", args.str(), out);
            }
            if (refresh && out.status == 200) out.status = 202;
            return true;
        }
        out = problem(404, "not_found", "There is no such game");
        return true;
    }
    if (p.size() >= 4 && p.size() <= 6 && p[0] == "api" && p[1] == "v1" && p[2] == "gui" && p[3] == "credentials") return credentialsRoute(request, p, out);
    if ((p.size() == 4 || p.size() == 5) && p[0] == "api" && p[1] == "v1" && p[2] == "gui" && p[3] == "update" ) {
        StatusSnapshot status;
        if (p.size() == 4) {
            if (request.method == "GET") { askGui("update.get", "{}", out); return true; }
            if (request.method == "DELETE") {
                if (!mayWrite(out, false, status)) return true;
                askGui("update.cancel", "{}", out);
                return true;
            }
            out = problem(405, "invalid_request", "This address answers GET and DELETE");
            out.headers.push_back({"Allow", "GET, DELETE"});
            return true;
        }
        if (p[4] != "check" && p[4] != "install") { out = problem(404, "not_found", "There is nothing here"); return true; }
        if (request.method != "POST") {
            out = problem(405, "invalid_request", "This address only answers POST");
            out.headers.push_back({"Allow", "POST"});
            return true;
        }
        const bool install = p[4] == "install";
        if (!mayWrite(out, install, status)) return true;
        if (install && status.discBackupRunning) { out = problem(409, "busy", "A disc backup is under way", "Wait until it has finished."); return true; }
        askGui(install ? "update.install" : "update.check", "{}", out);
        return true;
    }
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "library" && (p[3] == "scan" || p[3] == "artwork" || p[3] == "gameinfo")) {
        StatusSnapshot status;
        JsonWriter head;
        head.beginObject().key("job").value(p[3]);
        if (request.method == "GET") { head.endObject(); askGui("job.get", head.str(), out); return true; }
        if (request.method == "DELETE") {
            if (!mayWrite(out, false, status)) return true;
            head.endObject();
            askGui("job.cancel", head.str(), out);
            return true;
        }
        if (request.method == "POST") {
            if (!mayWrite(out, true, status)) return true;
            if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is under way", "Wait until it has finished."); return true; }
            JsonValue body;
            std::string error;
            if (!request.body.empty()) {
                if (request.body.size() > 8192 || !parseJson(request.body, body, error) || !body.isObject()) {
                    out = problem(400, "invalid_request", "The request is not valid", "Send a JSON object or nothing.");
                    return true;
                }
                if (body["systems"].type != JsonValue::Type::Null) { head.key("systems"); writeJsonValue(head, body["systems"]); }
                if (body["reload"].type != JsonValue::Type::Null) { head.key("reload"); writeJsonValue(head, body["reload"]); }
            }
            head.endObject();
            askGui("job.start", head.str(), out);
            return true;
        }
        out = problem(405, "invalid_request", "This address answers GET, POST and DELETE");
        out.headers.push_back({"Allow", "GET, POST, DELETE"});
        return true;
    }
    if (p.size() >= 3 && p[0] == "api" && p[1] == "v1" && p[2] == "disc" && discRoute(p, request, out)) return true;
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "disc" && (p[3] == "start" || p[3] == "backup")) {
        StatusSnapshot status;
        const std::string sub = p[3];
        auto methodNot = [&](const char *allowed) { out = problem(405, "invalid_request", std::string("This address answers ") + allowed); out.headers.push_back({"Allow", allowed}); };
        if (sub == "start") {
            if (request.method != "POST") { methodNot("POST"); return true; }
            if (!mayWrite(out, true, status)) return true;
            if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is using the drive"); return true; }
            askGui("disc.start", "{}", out);
            return true;
        }
        if (request.method == "GET") { askGui("disc.backup.get", "{}", out); return true; }
        if (request.method == "DELETE") {
            if (!mayWrite(out, false, status)) return true;
            askGui("disc.backup.cancel", "{}", out);
            return true;
        }
        if (request.method == "POST") {
            if (!mayWrite(out, true, status)) return true;
            JsonValue body;
            std::string error;
            if (request.body.size() > 1024 || !parseJson(request.body, body, error) || !body.isObject() || !body["targetId"].isString()) {
                out = problem(400, "invalid_request", "The request is not valid", "Send {\"targetId\": \"<id from GET /disc/backup>\"}.");
                return true;
            }
            askGui("disc.backup.start", request.body, out);
            return true;
        }
        methodNot("GET, POST, DELETE");
        return true;
    }
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "gui" && (p[3] == "backup" || p[3] == "restore")) {
        if (settings_.backupRoot.empty()) { out = problem(404, "not_found", "There is nothing here"); return true; }
        StatusSnapshot status;
        const auto flag = [&](const char *name) { const auto it = request.query.find(name); return it != request.query.end() && (it->second == "true" || it->second == "1"); };
        if (p[3] == "backup") {
            if (request.method == "GET") {   // download: the settings files as a tar.gz; the keys only for a client that may change things
                const bool keys = flag("includeKeys");
                if (keys && !mayWrite(out, true, status)) return true;
                std::string bytes, error;
                if (!backupArchive(settings_.backupRoot, keys, bytes, error, settings_.backupLists ? settings_.backupLists() : std::string())) { out = problem(404, "not_found", "There is nothing to back up", error); return true; }
                out = Response();
                out.contentType = "application/gzip";
                out.body = bytes;
                out.headers.push_back({"Content-Disposition", "attachment; filename=\"mister-pat-settings.tar.gz\""});
                out.headers.push_back({"Cache-Control", "no-store"});
                out.headers.push_back({"X-Content-Type-Options", "nosniff"});
                return true;
            }
            if (request.method == "POST") {   // the same backup as Settings -> System: to the connected USB drive
                if (!mayWrite(out, true, status)) return true;
                if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is under way", "Wait until it has finished."); return true; }
                std::string path, error;
                if (!backupToUsb(settings_.backupScript, path, error, settings_.backupLists ? settings_.backupLists() : std::string())) { out = problem(409, "backup_failed", "The settings backup was not made", error); return true; }
                JsonWriter j;
                j.beginObject().key("path").value(path).endObject();
                out = jsonOk(j);
                return true;
            }
            out = problem(405, "invalid_request", "This address answers GET and POST");
            out.headers.push_back({"Allow", "GET, POST"});
            return true;
        }
        if (request.method != "POST") {
            out = problem(405, "invalid_request", "This address only answers POST");
            out.headers.push_back({"Allow", "POST"});
            return true;
        }
        if (!mayWrite(out, true, status)) return true;
        if (!flag("confirm")) { out = problem(400, "confirm_required", "Restoring replaces the GUI's settings", "Send ?confirm=true once the user agreed."); return true; }
        if (status.discBackupRunning) { out = problem(409, "busy", "A disc backup is under way", "Wait until it has finished."); return true; }
        if (request.body.size() < 20 || (unsigned char)request.body[0] != 0x1f || (unsigned char)request.body[1] != 0x8b) {
            out = problem(400, "invalid_request", "The body is not a settings archive", "Send the tar.gz that GET /gui/backup or Settings -> System made, as the raw body.");
            return true;
        }
        const std::string staged = settings_.stageDir + "/restore.tar.gz";
        {
            FILE *f = fopen(staged.c_str(), "wb");
            const bool ok = f && fwrite(request.body.data(), 1, request.body.size(), f) == request.body.size();
            if (f) fclose(f);
            if (!ok) { remove(staged.c_str()); out = problem(500, "internal", "The archive could not be stored for the GUI"); return true; }
        }
        const std::vector<std::string> names = backupNames(staged);
        if (names.empty()) { remove(staged.c_str()); out = problem(400, "invalid_request", "The archive is not a GUI settings archive", "It may only hold the files a backup holds, each once."); return true; }
        JsonWriter args;
        args.beginObject().key("archive").value(staged).key("names").beginArray();
        for (const std::string &n : names) args.value(n);
        args.endArray().endObject();
        askGui("backup.restore", args.str(), out);
        remove(staged.c_str());
        return true;
    }
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "library" && p[3] == "folders") {
        if (request.method == "GET") { askGui("folders.get", "{}", out); return true; }
        if (request.method == "PUT") {
            StatusSnapshot status;
            if (!mayWrite(out, true, status)) return true;
            if (request.body.empty() || request.body.size() > 4096) {
                out = problem(400, "invalid_request", "The request is not valid", "Send a JSON object with the folders.");
                return true;
            }
            askGui("folders.put", request.body, out);
            return true;
        }
        out = problem(405, "invalid_request", "This address answers GET and PUT");
        out.headers.push_back({"Allow", "GET, PUT"});
        return true;
    }
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "library" && p[3] == "sources") {
        if (request.method == "GET") { askGui("sources.get", "{}", out); return true; }
        out = problem(405, "invalid_request", "This address answers GET");
        out.headers.push_back({"Allow", "GET"});
        return true;
    }
    if (p.size() == 5 && p[0] == "api" && p[1] == "v1" && p[2] == "library" && p[3] == "sources" && p[4] == "order") {
        if (request.method == "PUT") {
            StatusSnapshot status;
            if (!mayWrite(out, true, status)) return true;
            if (request.body.empty() || request.body.size() > 2048) {
                out = problem(400, "invalid_request", "The request is not valid", "Send a JSON object with order or disabled.");
                return true;
            }
            askGui("sources.put", request.body, out);
            return true;
        }
        out = problem(405, "invalid_request", "This address answers PUT");
        out.headers.push_back({"Allow", "PUT"});
        return true;
    }
    if (p.size() == 4 && p[0] == "api" && p[1] == "v1" && p[2] == "gui" && p[3] == "settings") {
        if (request.method == "GET") { askGui("settings.get", "{}", out); return true; }
        if (request.method == "PATCH") {
            StatusSnapshot status;
            if (!mayWrite(out, true, status)) return true;
            if (request.body.empty() || request.body.size() > 4096) {
                out = problem(400, "invalid_request", "The request is not valid", "Send a JSON object with the settings to change.");
                return true;
            }
            askGui("settings.patch", request.body, out);
            return true;
        }
        out = problem(405, "invalid_request", "This address answers GET and PATCH");
        out.headers.push_back({"Allow", "GET, PATCH"});
        return true;
    }
    return false;
}

}  // namespace api
