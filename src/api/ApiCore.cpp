#include "api/ApiCore.h"

#include <chrono>

#include "api/ApiLibrary.h"
#include "api/Events.h"
#include "api/ApiToken.h"
#include "api/HostCheck.h"
#include "api/JsonWriter.h"

namespace api {
namespace {

constexpr const char *kApiVersion = "1";

// The token of "Authorization: Bearer <token>"; empty when the header has another form.
std::string bearerOf(const std::string &header) {
    static const char kPrefix[] = "bearer ";
    if (header.size() <= sizeof kPrefix - 1) return std::string();
    for (size_t i = 0; i < sizeof kPrefix - 1; ++i) {
        char c = header[i];
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (c != kPrefix[i]) return std::string();
    }
    return header.substr(sizeof kPrefix - 1);
}

void common(Response &r) {
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
}

}  // namespace

Api::Api(const ApiSettings &settings, std::shared_ptr<StatusSource> status, std::shared_ptr<LibrarySource> library, std::shared_ptr<PlayControl> play, std::shared_ptr<PlaylistStore> playlists)
    : settings_(settings), source_(std::move(status)), library_(std::move(library)), play_(std::move(play)), playlists_(std::move(playlists)) {
    hub_ = std::make_shared<EventHub>();
    if (!settings_.now) settings_.now = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
}

void Api::setConfig(const ApiConfig &config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
}

ApiConfig Api::config() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

double Api::now() const { return settings_.now(); }

Response Api::problem(int status, const std::string &code, const std::string &title, const std::string &detail) {
    JsonWriter j;
    j.beginObject().key("type").value("about:blank").key("title").value(title).key("status").value(status).key("code").value(code);
    if (!detail.empty()) j.key("detail").value(detail);
    j.endObject();
    Response r;
    r.status = status;
    r.contentType = "application/problem+json";
    r.body = j.str();
    common(r);
    return r;
}

Response Api::info() const {
    const ApiConfig c = config();
    JsonWriter j;
    j.beginObject().key("name").value("MiSTer Pat's GUI").key("apiVersion").value(kApiVersion).key("version").value(settings_.version)
        .key("authRequired").value(true).key("mcp").value(c.mcp).key("control").value(c.allowControl)
        .key("manageGames").value(c.allowManageGames).endObject();
    Response r;
    r.body = j.str();
    common(r);
    return r;
}

Response Api::status() const {
    const StatusSnapshot s = source_ ? source_->read() : StatusSnapshot();
    JsonWriter j;
    j.beginObject().key("gui").value(s.guiShowing ? "showing" : "away");
    // The game, its system and its id come with the launch record (the next steps); until then Main's core name is all there is.
    j.key("core").beginObject().key("name").value(s.coreName);
    if (!s.gamePath.empty() && s.coreName != "MENU") {
        // The id is the group's: ask the library which game has the started file as a version.
        std::string groupPath = s.gamePath;
        if (library_) groupPath = library_->gamePathOf(s.gameSystem, s.gamePath);
        j.key("game").value(s.gameTitle).key("system").value(systemIdOf(s.gameSystem)).key("gameId").value(gameIdOf(groupPath));
    } else {
        j.key("game").value("").key("system").null().key("gameId").null();
    }
    j.endObject();
    j.key("jobs").beginObject().key("libraryScan").value(s.libraryScanRunning ? "running" : "idle")
        .key("discBackup").value(s.discBackupRunning ? "running" : "idle").endObject();
    j.key("kiosk").value(s.kiosk).endObject();
    Response r;
    r.body = j.str();
    common(r);
    return r;
}

Response Api::helpList() const {
    JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (const HelpTopic &t : settings_.help) {
        j.beginObject().key("id").value(t.id).key("title").value(t.title).key("summary").value(t.summary);
        if (!t.url.empty()) j.key("url").value(t.url);
        j.endObject();
    }
    j.endArray().endObject();
    Response r;
    r.body = j.str();
    common(r);
    return r;
}

Response Api::helpTopic(const std::string &id) const {
    for (const HelpTopic &t : settings_.help) {
        if (t.id != id) continue;
        Response r;
        r.contentType = "text/markdown; charset=utf-8";
        r.body = t.text;
        common(r);
        return r;
    }
    return problem(404, "not_found", "There is no such help topic");
}

Response Api::handle(const Request &request) {
    if (!hostAllowed(request.host, settings_.hostNames))
        return problem(421, "invalid_request", "This address is not accepted", "The Host header must be the MiSTer's IP address or name.");

    enum class Route { None, Info, OpenApi, Status, Library, Help, HelpTopic, Mcp } route = Route::None;
    bool needsToken = true;
    if (request.path == "/api/v1") { route = Route::Info; needsToken = false; }
    else if (request.path == "/api/v1/openapi.yaml") { route = Route::OpenApi; needsToken = false; }
    else if (request.path == "/api/v1/status") route = Route::Status;
    else if (request.path == "/api/v1/library") route = Route::Library;
    else if (request.path == "/mcp") route = Route::Mcp;
    else if (request.path == "/api/v1/help") route = Route::Help;
    else if (request.path.compare(0, 13, "/api/v1/help/") == 0 && request.path.size() > 13 && request.path.find('/', 13) == std::string::npos) route = Route::HelpTopic;
    if (route == Route::None) {
        // Unknown paths answer 404 only with a good token, so the surface is not mapped by anyone without it.
        if (request.path.compare(0, 8, "/api/v1/") != 0 && request.path != "/api/v1")
            return problem(404, "not_found", "There is nothing here");
    }

    if (needsToken) {
        const double t = now();
        const GuessLimiter::Verdict locked = limiter_.check(request.remote, t);
        if (locked.locked) {
            Response r = problem(429, "rate_limited", "Too many wrong tokens", "Try again in " + std::to_string(locked.retryAfter) + " seconds.");
            r.headers.push_back({"Retry-After", std::to_string(locked.retryAfter)});
            return r;
        }
        const std::string given = bearerOf(request.authorization);
        if (given.empty() || !tokenMatches(config().token, given)) {
            Response r = problem(401, "unauthorized", "The access token is missing or wrong", "Send it as Authorization: Bearer <token>.");
            r.headers.push_back({"WWW-Authenticate", "Bearer"});
            if (!given.empty()) r.delayMs = limiter_.wrong(request.remote, t).delayMs;   // only a wrong token counts as a guess, not a missing one
            return r;
        }
        if (route == Route::None) {
            Response r;
            if (playRoute(request, r)) return r;
            if (installRoute(request, r)) return r;
            if (playlistRoute(request, r)) return r;
            if (curationRoute(request, r)) return r;
            if (folderRoute(request, r)) return r;
            if (iniRoute(request, r)) return r;
            if (controllerRoute(request, r)) return r;
            if (misterRoute(request, r)) return r;
            if (guiRoute(request, r)) return r;
            if (iconsRoute(request, r)) return r;
            if (library_) {
                LibraryHooks hooks;
                hooks.arcade = [this](std::set<std::string> &working, std::set<std::string> &broken, Response &error) { return arcadeVerdicts(working, broken, error); };
                hooks.playlist = [this](const std::string &id, std::set<std::string> &paths, std::set<std::string> &systems, Response &error) { return playlistGames(id, paths, systems, error); };
                if (libraryRoute(*library_, request, r, &hooks)) return r;
            }
            return problem(404, "not_found", "There is nothing here");
        }
    }

    if (route == Route::Mcp && request.method == "POST") {
        if (!config().mcp) return problem(403, "mcp_off", "MCP is switched off", "Turn on MCP in Settings > System > API.");
        return mcp(request);
    }
    if (request.method != "GET" || route == Route::Mcp) {
        Response r = problem(405, "invalid_request", "This address only answers GET");
        r.headers.push_back({"Allow", route == Route::Mcp ? "POST" : "GET"});
        return r;
    }
    switch (route) {
        case Route::Info: return info();
        case Route::Status: return status();
        case Route::Help: return helpList();
        case Route::HelpTopic: return helpTopic(request.path.substr(13));
        case Route::Library: {
            if (!library_) return problem(404, "not_found", "There is nothing here");
            return libraryOverview(*library_, source_ && source_->read().libraryScanRunning);
        }
        case Route::OpenApi: {
            Response r;
            r.contentType = "application/yaml";
            r.body = settings_.openApi;
            common(r);
            return r;
        }
        case Route::Mcp: break;
        case Route::None: break;
    }
    return problem(404, "not_found", "There is nothing here");
}

}  // namespace api
