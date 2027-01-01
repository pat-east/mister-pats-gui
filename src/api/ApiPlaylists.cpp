#include <map>
#include <algorithm>
#include <cstdlib>
#include <set>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"
#include "api/PlaylistStore.h"

// /playlists: Favorites, Recently played and the user's lists (docs/openapi.yaml, tag Playlists). The data are the device's own files; after a change the
// service sends the refresh signal so the menu GUI reads them again.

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

Response jsonResponse(int status, const JsonWriter &j) {
    Response r;
    r.status = status;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

void writeMeta(JsonWriter &j, const PlaylistMeta &m) {
    j.key("id").value(m.id).key("name").value(m.name).key("icon").value(m.icon).key("builtIn").value(m.builtIn).key("count").value(m.count);
}

Response bad(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

// The refusal for a result that is not Ok, or an empty Response (status 0) for Ok.
Response refusal(PlaylistResult r) {
    switch (r) {
        case PlaylistResult::Ok: return Response();
        case PlaylistResult::Empty: return bad("The name must not be empty.");
        case PlaylistResult::TooLong: return bad("The name is at most 32 characters.");
        case PlaylistResult::BadIcon: return bad("The icon is not one of the GUI's icons.");
        case PlaylistResult::Exists: return Api::problem(409, "exists", "A list with this name exists");
        case PlaylistResult::Reserved: return Api::problem(409, "reserved", "This name belongs to a built-in list");
        case PlaylistResult::NotFound: return Api::problem(404, "not_found", "There is no such list");
        case PlaylistResult::BuiltIn: return Api::problem(409, "built_in", "Favorites and Recently played cannot be changed this way");
        case PlaylistResult::WriteFailed: return Api::problem(500, "write_failed", "The list could not be saved", "The SD card may be full or read-only.");
    }
    return Api::problem(500, "internal", "Something went wrong inside the API");
}

}  // namespace

bool Api::playlistRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    if (p.size() < 3 || p[0] != "api" || p[1] != "v1" || p[2] != "playlists") return false;
    // /playlists, /playlists/{id}, /playlists/{id}/games, /playlists/{id}/games/{systemId}/{gameId}
    const bool shape = p.size() == 3 || p.size() == 4 || (p.size() == 5 && p[4] == "games") || (p.size() == 7 && p[4] == "games");
    if (!shape) { out = problem(404, "not_found", "There is nothing here"); return true; }
    if (!playlists_) { out = problem(404, "not_found", "There is nothing here"); return true; }

    auto methodNot = [&](const char *allowed) {
        out = problem(405, "invalid_request", std::string("This address answers ") + allowed);
        out.headers.push_back({"Allow", allowed});
    };
    auto changed = [&] { if (settings_.onDataChanged) settings_.onDataChanged(); };
    auto parseBody = [&](JsonValue &body, bool required) {
        if (request.body.empty()) { if (required) { out = bad("A JSON body is needed."); return false; } return true; }
        std::string error;
        if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return false; }
        return true;
    };
    // The game a (systemId, gameId) pair names, with the paths of all its versions.
    struct Found { LibSystem system; LibGame game; };
    auto findGame = [&](const std::string &systemId, const std::string &gameId, Found &f) {
        if (!library_) return false;
        for (const LibSystem &s : library_->systems()) {
            if (systemIdOf(s.name) != systemId) continue;
            for (LibGame &g : library_->gamesOf(s.name)) if (isGameId(g.path, gameId)) { f.system = s; f.game = std::move(g); return true; }
        }
        return false;
    };
    auto pathsOf = [](const LibGame &g) {
        std::vector<std::string> paths{g.path};
        for (const LibVersion &v : g.versions) if (std::find(paths.begin(), paths.end(), v.path) == paths.end()) paths.push_back(v.path);
        return paths;
    };

    // ---- /playlists
    if (p.size() == 3) {
        if (request.method == "GET") {
            JsonWriter j;
            j.beginObject().key("items").beginArray();
            for (const PlaylistMeta &m : playlists_->lists()) { j.beginObject(); writeMeta(j, m); j.endObject(); }
            j.endArray().endObject();
            out = jsonResponse(200, j);
            return true;
        }
        if (request.method != "POST") { methodNot("GET, POST"); return true; }
        StatusSnapshot status;
        if (!mayWrite(out, false, status)) return true;
        JsonWriter unused;
        JsonValue body;
        if (!parseBody(body, true)) return true;
        const std::string name = body["name"].asString(), icon = body["icon"].asString();
        if (!icon.empty() && !playlistIconKnown(icon)) { out = bad("The icon is not one of the playlist icons. See GET /icons."); return true; }
        if (!body["name"].isString()) { out = bad("name is required."); return true; }
        const JsonValue &gamesList = body["games"];
        if (gamesList.isArray() && gamesList.items.size() > 100) { out = bad("games has at most 100 entries."); return true; }
        std::string id;
        const PlaylistResult made = playlists_->create(name, icon, id);
        if (made != PlaylistResult::Ok) { out = refusal(made); return true; }
        if (gamesList.isArray()) {
            for (const JsonValue &ref : gamesList.items) {
                Found f;
                if (!findGame(ref["systemId"].asString(), ref["gameId"].asString(), f)) continue;
                bool there;
                playlists_->add(id, {f.system.name, f.game.path, f.game.title}, there);
            }
        }
        changed();
        for (const PlaylistMeta &m : playlists_->lists()) {
            if (m.id != id) continue;
            JsonWriter j;
            j.beginObject();
            writeMeta(j, m);
            j.endObject();
            out = jsonResponse(201, j);
            return true;
        }
        out = problem(500, "internal", "Something went wrong inside the API");
        return true;
    }

    const std::string &id = p[3];

    // ---- /playlists/{id}
    if (p.size() == 4) {
        if (request.method == "GET") {
            const std::vector<PlaylistMeta> all = playlists_->lists();
            const auto meta = std::find_if(all.begin(), all.end(), [&](const PlaylistMeta &m) { return m.id == id; });
            std::vector<PlaylistEntry> entries;
            if (meta == all.end() || !playlists_->entries(id, entries)) { out = problem(404, "not_found", "There is no such list"); return true; }
            long offset = 0, limit = 50;
            auto number = [&](const char *name, long minimum, long maximum, long &to) {
                const auto f = request.query.find(name);
                if (f == request.query.end()) return true;
                const std::string &t = f->second;
                if (t.empty() || t.size() > 9 || t.find_first_not_of("0123456789") != std::string::npos) return false;
                to = std::atol(t.c_str());
                return to >= minimum && to <= maximum;
            };
            if (!number("offset", 0, 100000000, offset) || !number("limit", 1, 200, limit)) { out = bad("offset must be 0 or more and limit 1 to 200."); return true; }
            const std::vector<LibSystem> systems = library_ ? library_->systems() : std::vector<LibSystem>();
            std::vector<PlaylistEntry> favoriteEntries;
            playlists_->entries("favorites", favoriteEntries);
            std::set<std::string> favorites;
            for (const PlaylistEntry &e : favoriteEntries) favorites.insert(e.path);
            // Each entry once per game: its group's id (versions collapse), skipping what the library does not know.
            struct Row { const LibSystem *system; std::string path, title; };
            std::vector<Row> rows;
            std::set<std::string> seen;
            // A system is asked once per request: asking for it is expensive (DeviceLibrary reloads the library after a few).
            // Per system: every version's file -> its game's path; and the games of which some version is a favorite.
            std::map<std::string, std::map<std::string, std::string>> groups;
            std::set<std::string> favoriteGames;
            auto gameOf = [&](const std::string &system, const std::string &path) {
                auto known = groups.find(system);
                if (known == groups.end()) {
                    known = groups.emplace(system, std::map<std::string, std::string>()).first;
                    for (const LibGame &g : library_->gamesOf(system, false)) {
                        known->second.emplace(g.path, g.path);
                        bool favorite = favorites.count(g.path) > 0;
                        for (const LibVersion &v : g.versions) { known->second.emplace(v.path, g.path); favorite = favorite || favorites.count(v.path) > 0; }
                        if (favorite) favoriteGames.insert(system + "\x1f" + g.path);
                    }
                }
                const auto found = known->second.find(path);
                return found == known->second.end() ? path : found->second;
            };
            for (const PlaylistEntry &e : entries) {
                const LibSystem *system = nullptr;
                for (const LibSystem &s : systems) if (s.name == e.system) system = &s;
                if (!system) continue;
                const std::string group = gameOf(system->name, e.path);
                if (!seen.insert(system->name + "\x1f" + group).second) continue;
                rows.push_back({system, group, e.name});
            }
            JsonWriter j;
            j.beginObject();
            writeMeta(j, *meta);
            j.key("games").beginObject().key("items").beginArray();
            long shown = 0;
            for (long i = offset; i < long(rows.size()) && shown < limit; ++i, ++shown) {
                const Row &r = rows[size_t(i)];
                j.beginObject().key("systemId").value(systemIdOf(r.system->name)).key("gameId").value(gameIdOf(r.path)).key("title").value(r.title)
                    .key("systemName").value(shownSystemName(r.system->name)).key("favorite").value(favoriteGames.count(r.system->name + "\x1f" + r.path) > 0).endObject();
            }
            j.endArray().key("total").value(long(rows.size())).key("offset").value(offset).key("limit").value(limit).endObject().endObject();
            out = jsonResponse(200, j);
            return true;
        }
        if (request.method == "PATCH") {
            StatusSnapshot status;
            if (!mayWrite(out, false, status)) return true;
            JsonValue body;
            if (!parseBody(body, true)) return true;
            const bool hasName = body["name"].isString(), hasIcon = body["icon"].isString();
            if (!hasName && !hasIcon) { out = bad("Send name or icon."); return true; }
            const std::string name = body["name"].asString(), icon = body["icon"].asString();
            if (hasIcon && !playlistIconKnown(icon)) { out = bad("The icon is not one of the playlist icons. See GET /icons."); return true; }
            const PlaylistResult r = playlists_->update(id, hasName ? &name : nullptr, hasIcon ? &icon : nullptr);
            if (r != PlaylistResult::Ok) { out = refusal(r); return true; }
            changed();
            for (const PlaylistMeta &m : playlists_->lists()) {
                if (m.id != id) continue;
                JsonWriter j;
                j.beginObject();
                writeMeta(j, m);
                j.endObject();
                out = jsonResponse(200, j);
                return true;
            }
            out = problem(404, "not_found", "There is no such list");
            return true;
        }
        if (request.method == "DELETE") {
            StatusSnapshot status;
            if (!mayWrite(out, false, status)) return true;
            const PlaylistResult r = playlists_->remove(id);
            if (r != PlaylistResult::Ok) { out = refusal(r); return true; }
            changed();
            out.status = 204;
            return true;
        }
        methodNot("GET, PATCH, DELETE");
        return true;
    }

    // ---- /playlists/{id}/games (many at once)
    if (p.size() == 5) {
        if (request.method != "POST") { methodNot("POST"); return true; }
        StatusSnapshot status;
        if (!mayWrite(out, false, status)) return true;
        JsonValue body;
        if (!parseBody(body, true)) return true;
        const JsonValue &list = body["games"];
        if (!list.isArray() || list.items.empty() || list.items.size() > 100) { out = bad("games must be a list of 1 to 100 games."); return true; }
        std::vector<PlaylistEntry> existing;
        if (!playlists_->entries(id, existing)) { out = problem(404, "not_found", "There is no such list"); return true; }
        long added = 0, already = 0;
        std::vector<std::pair<std::string, std::string>> missing;
        for (const JsonValue &ref : list.items) {
            Found f;
            if (!findGame(ref["systemId"].asString(), ref["gameId"].asString(), f)) { missing.push_back({ref["systemId"].asString(), ref["gameId"].asString()}); continue; }
            bool there = false;
            const PlaylistResult r = playlists_->add(id, {f.system.name, f.game.path, f.game.title}, there);
            if (r != PlaylistResult::Ok) { out = refusal(r); if (added > 0) changed(); return true; }
            if (there) ++already; else ++added;
        }
        if (added > 0) changed();
        JsonWriter j;
        j.beginObject().key("added").value(added).key("alreadyIn").value(already).key("notFound").beginArray();
        for (const auto &m : missing) j.beginObject().key("systemId").value(m.first).key("gameId").value(m.second).endObject();
        j.endArray().endObject();
        out = jsonResponse(200, j);
        return true;
    }

    // ---- /playlists/{id}/games/{systemId}/{gameId}
    if (request.method != "PUT" && request.method != "DELETE") { methodNot("PUT, DELETE"); return true; }
    StatusSnapshot status;
    if (!mayWrite(out, false, status)) return true;
    Found f;
    if (!findGame(p[5], p[6], f)) { out = problem(404, "not_found", "There is no such game"); return true; }
    if (request.method == "PUT") {
        bool there = false;
        const PlaylistResult r = playlists_->add(id, {f.system.name, f.game.path, f.game.title}, there);
        if (r != PlaylistResult::Ok) { out = refusal(r); if (r == PlaylistResult::BuiltIn) out = problem(409, "built_in", "Recently played cannot be added to"); return true; }
        if (!there) changed();
    } else {
        const PlaylistResult r = playlists_->removeGame(id, pathsOf(f.game));
        if (r != PlaylistResult::Ok) { out = refusal(r); return true; }
        changed();
    }
    out.status = 204;
    return true;
}

}  // namespace api
