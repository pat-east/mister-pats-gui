#include <cstdio>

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

void Api::askGui(const std::string &op, const std::string &argsJson, Response &out) {
    const StatusSnapshot status = source_ ? source_->read() : StatusSnapshot();
    if (!gui_) { out = problem(404, "not_found", "There is nothing here"); return; }
    if (!status.guiShowing) {
        out = problem(409, "gui_not_showing", "The menu GUI is not on screen", "A game is running. End it with return_to_menu first; then ask again.");
        return;
    }
    int code = 0;
    std::string body;
    if (!gui_->call(op, argsJson, 3000, code, body)) {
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
    if (p.size() == 6 && p[0] == "api" && p[1] == "v1" && p[2] == "games" && p[5] == "achievements") {
        if (request.method != "GET") {
            out = problem(405, "invalid_request", "This address only answers GET");
            out.headers.push_back({"Allow", "GET"});
            return true;
        }
        if (!library_) return false;
        const LibSystem *system = nullptr;
        const std::vector<LibSystem> systems = library_->systems();
        for (const LibSystem &s : systems) if (systemIdOf(s.name) == p[3]) { system = &s; break; }
        if (!system) { out = problem(404, "not_found", "There is no such system"); return true; }
        for (const LibGame &game : library_->gamesOf(system->name)) {
            if (gameIdOf(game.path) != p[4]) continue;
            std::string path = game.path;
            const auto wanted = request.query.find("versionId");
            if (wanted != request.query.end() && !wanted->second.empty()) {
                path.clear();
                if (versionIdOf(game.path) == wanted->second) path = game.path;
                for (const LibVersion &v : game.versions) if (versionIdOf(v.path) == wanted->second) path = v.path;
                if (path.empty()) { out = problem(404, "not_found", "The game has no such version"); return true; }
            }
            JsonWriter args;
            args.beginObject().key("system").value(system->name).key("game").value(game.path).key("version").value(path == game.path ? std::string() : path).endObject();
            askGui("achievements", args.str(), out);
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
            }
            head.endObject();
            askGui("job.start", head.str(), out);
            return true;
        }
        out = problem(405, "invalid_request", "This address answers GET, POST and DELETE");
        out.headers.push_back({"Allow", "GET, POST, DELETE"});
        return true;
    }
    if (p.size() >= 3 && p.size() <= 4 && p[0] == "api" && p[1] == "v1" && p[2] == "disc" && (p.size() == 3 || p[3] == "start" || p[3] == "backup")) {
        StatusSnapshot status;
        const std::string sub = p.size() == 3 ? "" : p[3];
        auto methodNot = [&](const char *allowed) { out = problem(405, "invalid_request", std::string("This address answers ") + allowed); out.headers.push_back({"Allow", allowed}); };
        if (sub.empty()) { if (request.method != "GET") methodNot("GET"); else askGui("disc.get", "{}", out); return true; }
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
                if (!backupArchive(settings_.backupRoot, keys, bytes, error)) { out = problem(404, "not_found", "There is nothing to back up", error); return true; }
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
                if (!backupToUsb(settings_.backupScript, path, error)) { out = problem(409, "backup_failed", "The settings backup was not made", error); return true; }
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
