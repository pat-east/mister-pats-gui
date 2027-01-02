#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/CurationStore.h"
#include "api/GameRefreshState.h"
#include "api/JsonWriter.h"

// /library/curation: the games whose file is gone or in doubt and `locate`; one game with rename, preferred version, merge, split, their log with
// undo, its reference to a source and the refresh of its data (docs/openapi.yaml, tag Curation).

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

Response jsonResponse(const JsonWriter &j) {
    Response r;
    r.status = 200;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

Response bad(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

Response databaseOff() { return Api::problem(409, "database_off", "This needs the database", "The GUI has no database at the moment."); }

bool number(const Request &request, const char *name, long minimum, long maximum, long &out) {
    const auto it = request.query.find(name);
    if (it == request.query.end()) return true;
    char *end = nullptr;
    const long value = std::strtol(it->second.c_str(), &end, 10);
    if (it->second.empty() || *end || value < minimum || value > maximum) return false;
    out = value;
    return true;
}

std::string parameter(const Request &request, const char *name) {
    const auto it = request.query.find(name);
    return it == request.query.end() ? std::string() : it->second;
}

// "a/b/Game.sfc" -> "Game.sfc" and "b".
std::string lastPart(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
std::string folderOf(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : lastPart(path.substr(0, slash));
}

// A whole number of 0 or more when the member is there; false when it is something else.
bool whole(const JsonValue &value, long &out) {
    if (value.type == JsonValue::Type::Null) return true;
    if (!value.isNumber() || value.number < 0 || value.number > 1e9 || std::floor(value.number) != value.number) return false;
    out = long(value.number);
    return true;
}

std::string referenceUrl(long platformId, long gameId) {
    return "https://www.screenscraper.fr/gameinfos.php?plateforme=" + std::to_string(platformId) + "&gameid=" + std::to_string(gameId);
}

// The number of one parameter of an address, 0 when it is not there or no number of 1 to a billion.
long urlNumber(const std::string &url, const std::string &name) {
    for (size_t at = url.find(name + "="); at != std::string::npos; at = url.find(name + "=", at + 1)) {
        if (at == 0 || (url[at - 1] != '?' && url[at - 1] != '&')) continue;
        const char *from = url.c_str() + at + name.size() + 1;
        char *end = nullptr;
        const long value = std::strtol(from, &end, 10);
        return end != from && (!*end || *end == '&' || *end == '#') && value > 0 && value <= 1000000000 ? value : 0;
    }
    return 0;
}

// The reference of a request: the address of the game's page, or its two numbers.
bool referenceIn(const JsonValue &body, long &platformId, long &gameId) {
    const JsonValue &url = body["url"];
    if (url.isString()) {
        const std::string text = url.asString();
        if (text.find("screenscraper.fr/") == std::string::npos) return false;
        platformId = urlNumber(text, "plateforme");
        gameId = urlNumber(text, "gameid");
    } else if (!whole(body["platformId"], platformId) || !whole(body["gameId"], gameId)) {
        return false;
    }
    return platformId > 0 && gameId > 0;
}

// The file a refresh is asked for: the preferred one that is there, else any that is there.
std::string refreshPath(const CurationEntry &e) {
    for (const CurationFile &f : e.files)
        if (f.preferred && f.state == "ok") return f.path;
    for (const CurationFile &f : e.files)
        if (f.state == "ok") return f.path;
    return e.files.empty() ? std::string() : e.files.front().path;
}

// The body of a refresh, checked and written out in full for the GUI; false with what is wrong.
bool refreshArguments(const std::string &text, const CurationEntry &entry, std::string &args, std::string &wrong) {
    JsonValue body;
    std::string error;
    if (text.empty()) body.type = JsonValue::Type::Object;
    else if (!parseJson(text, body, error) || !body.isObject()) { wrong = "The body must be a JSON object."; return false; }
    for (const char *flag : {"replaceCover", "dryRun"})
        if (body[flag].type != JsonValue::Type::Null && body[flag].type != JsonValue::Type::Bool) { wrong = std::string(flag) + " is true or false."; return false; }
    const JsonValue &sources = body["sources"];
    if (sources.type != JsonValue::Type::Null) {
        bool valid = sources.isArray() && !sources.items.empty();
        for (const JsonValue &s : sources.items) valid = valid && s.isString() && s.asString() == "screenscraper";
        if (!valid) { wrong = "sources is a list with screenscraper; no other source can be refreshed yet."; return false; }
    }
    const std::vector<std::string> kinds = {"info", "video", "cover", "screenshots"};
    std::vector<std::string> data;
    const JsonValue &asked = body["data"];
    if (asked.type == JsonValue::Type::Null) data = kinds;
    else {
        bool valid = asked.isArray() && !asked.items.empty();
        for (const JsonValue &item : asked.items) {
            const std::string kind = item.isString() ? item.asString() : std::string();
            valid = valid && std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
            data.push_back(kind);
        }
        if (!valid) { wrong = "data is a list of info, video, cover and screenshots."; return false; }
    }
    JsonWriter j;
    j.beginObject().key("entryId").value(entry.entryId).key("system").value(entry.system).key("path").value(refreshPath(entry))
        .key("replaceCover").value(body["replaceCover"].boolean).key("dryRun").value(body["dryRun"].boolean).key("data").beginArray();
    for (const std::string &kind : data) j.value(kind);
    j.endArray().endObject();
    args = j.str();
    return true;
}

void writeEntry(JsonWriter &j, const CurationEntry &e) {
    const std::string systemId = systemIdOf(e.system), gameId = "g" + e.entryId;
    j.beginObject().key("entryId").value(e.entryId).key("uid").value(systemId + "." + gameId).key("gameId").value(gameId).key("systemId").value(systemId)
        .key("systemName").value(shownSystemName(e.system)).key("title").value(e.title).key("name");
    if (e.name.empty()) j.null();
    else j.value(e.name);
    j.key("rev").value(e.rev);
    j.key("titles").beginArray();
    for (const CurationTitle &t : e.titles) j.beginObject().key("title").value(t.title).key("source").value(t.source).key("region").value(t.region).endObject();
    j.endArray();
    j.key("files").beginArray();
    for (const CurationFile &f : e.files)
        j.beginObject().key("fileId").value(long(f.fileId)).key("fileName").value(lastPart(f.path)).key("folder").value(folderOf(f.path))
            .key("versionId").value(versionIdOf(f.path)).key("region").value(f.region).key("release").value(f.release).key("revision").value(f.revision)
            .key("state").value(f.state).key("preferred").value(f.preferred).endObject();
    j.endArray();
    j.key("mergedIds").beginArray();
    for (const std::string &id : e.mergedIds) j.value(id);
    j.endArray();
    j.key("refs").beginArray();
    for (const CurationRef &r : e.refs) {
        j.beginObject().key("source").value(r.source);
        if (r.none) j.key("none").value(true);
        else if (r.source == "screenscraper")
            j.key("platformId").value(r.platformId).key("gameId").value(r.gameId).key("url").value(referenceUrl(r.platformId, r.gameId));
        else j.key("gameId").value(r.gameId).key("url").value("https://thegamesdb.net/game.php?id=" + std::to_string(r.gameId));
        j.endObject();
    }
    j.endArray().endObject();
}

Response changeResponse(bool dryRun, const CurationOutcome &done, bool merge, bool chosen = false) {
    JsonWriter j;
    j.beginObject().key("dryRun").value(dryRun).key("batchId");
    if (done.batch.empty()) j.null();
    else j.value(done.batch);
    j.key("entry");
    writeEntry(j, done.entry);
    if (done.hasOther) {
        j.key("newEntry");
        writeEntry(j, done.other);
    }
    j.key("titleBefore").value(done.titleBefore);
    if (merge || chosen) {
        j.key("preferredFileId");
        if (done.preferredFile) j.value(long(done.preferredFile));
        else j.null();
    }
    if (merge) {
        j.key("dropped").beginObject().key("name").value(done.droppedName).key("preferredFileName").value(lastPart(done.droppedPreferred)).endObject();
        j.key("listEntriesRemoved").value(done.listEntriesRemoved);
    }
    j.key("warnings").beginArray();
    for (const std::string &warning : done.warnings) j.value(warning);
    j.endArray().endObject();
    return jsonResponse(j);
}

// Why a chosen version may not be the one that starts.
std::vector<std::string> choiceWarnings(const CurationEntry &entry, long long fileId) {
    bool missing = false, msu = false;
    for (const CurationFile &f : entry.files) {
        if (f.fileId == fileId) missing = f.state != "ok";
        else if (f.state == "ok" && isMsuVersion(f.path)) msu = true;
    }
    std::vector<std::string> out;
    if (missing) out.push_back("file_missing");
    if (msu) out.push_back("msu_first");
    return out;
}

Response refusal(CurationResult result) {
    switch (result) {
        case CurationResult::NoSuchEntry:
            return Api::problem(404, "not_found", "There is no such entry", "It may have been merged into another one: read the list again.");
        case CurationResult::NoSuchFile: return Api::problem(404, "no_such_file", "This file is not part of the game");
        case CurationResult::SameEntry: return Api::problem(409, "same_entry", "A game cannot be added to itself");
        case CurationResult::OtherSystem: return Api::problem(409, "other_system", "Both games must be of the same system");
        case CurationResult::Stale: return Api::problem(409, "stale", "The game was changed in the meantime", "Read it again and send its rev.");
        case CurationResult::NothingLeft: return Api::problem(409, "nothing_left", "At least one file has to stay");
        case CurationResult::BadName: return bad("A name has 1 to 120 characters on one line.");
        case CurationResult::NoSuchEdit: return Api::problem(404, "not_found", "There is no such change");
        case CurationResult::AlreadyUndone: return Api::problem(409, "already_undone", "This change was taken back already");
        case CurationResult::ChangedSince:
            return Api::problem(409, "changed_since", "The game was changed again since", "Take the later change back first.");
        case CurationResult::Unavailable: return databaseOff();
        case CurationResult::Done:
        case CurationResult::Failed: break;
    }
    return Api::problem(500, "internal", "The change could not be saved");
}

void writeSuggestion(JsonWriter &j, const CurationSuggestion &s) {
    const std::string systemId = systemIdOf(s.system);
    j.beginObject().key("id").value(s.id).key("kind").value(s.kind).key("reason").value(s.reason).key("systemId").value(systemId)
        .key("systemName").value(shownSystemName(s.system)).key("dismissed").value(s.dismissed);
    j.key("warnings").beginArray();
    if (s.bothMsu) j.value("both_msu");
    j.endArray();
    j.key("games").beginArray();
    for (const CurationSuggestionGame &g : s.games) {
        j.beginObject().key("entryId").value(g.entryId).key("uid").value(systemId + ".g" + g.entryId).key("title").value(g.title).key("rev").value(g.rev);
        j.key("files").beginArray();
        for (const CurationSuggestionFile &f : g.files) j.beginObject().key("fileId").value(long(f.fileId)).key("fileName").value(f.fileName).endObject();
        j.endArray().endObject();
    }
    j.endArray();
    if (s.kind == "split") {
        j.key("groups").beginArray();
        for (const CurationSuggestionGroup &g : s.groups) {
            j.beginObject().key("label").value(g.label).key("fileIds").beginArray();
            for (long long id : g.fileIds) j.value(long(id));
            j.endArray().key("suggestedName").value(g.name).endObject();
        }
        j.endArray();
    }
    j.endObject();
}

}  // namespace

// The folders left out of the GUI (docs/CURATION.md, U22): /library/hidden-folders and /library/hidden-folders/{systemId}.
bool Api::folderRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    if (p.size() < 4 || p.size() > 5 || p[0] != "api" || p[1] != "v1" || p[2] != "library" || p[3] != "hidden-folders") return false;
    if (!curation_) { out = problem(404, "not_found", "There is nothing here"); return true; }
    const bool one = p.size() == 5, put = one && request.method == "PUT";
    if (request.method != "GET" && !put) {
        out = problem(405, "invalid_request", one ? "This address answers GET and PUT" : "This address answers GET");
        out.headers.push_back({"Allow", one ? "GET, PUT" : "GET"});
        return true;
    }
    std::vector<CurationFolders> all;
    CurationResult result = curation_->folders(all);
    if (result != CurationResult::Done) { out = refusal(result); return true; }

    auto write = [](JsonWriter &j, const CurationFolders &s, bool withFolders) {
        j.key("systemId").value(systemIdOf(s.system)).key("systemName").value(s.system).key("files").value(s.files).key("hiddenFiles").value(s.hiddenFiles)
            .key("hidden").beginArray();
        for (const std::string &rule : s.hidden) j.value(rule);
        j.endArray();
        if (!withFolders) return;
        j.key("folders").beginArray();
        for (const CurationFolder &f : s.folders) {
            j.beginObject().key("path").value(f.path).key("files").value(f.files).key("hiddenBy");
            if (f.hiddenBy.empty()) j.null();
            else j.value(f.hiddenBy);
            j.endObject();
        }
        j.endArray();
    };

    JsonWriter j;
    j.beginObject();
    if (!one) {
        j.key("items").beginArray();
        for (const CurationFolders &s : all) {
            if (s.hidden.empty()) continue;
            j.beginObject();
            write(j, s, false);
            j.endObject();
        }
        j.endArray().endObject();
        out = jsonResponse(j);
        return true;
    }
    const CurationFolders *found = nullptr;
    for (const CurationFolders &s : all)
        if (systemIdOf(s.system) == p[4]) found = &s;
    if (!found) { out = problem(404, "not_found", "There is no such system"); return true; }
    if (!put) {
        write(j, *found, true);
        j.endObject();
        out = jsonResponse(j);
        return true;
    }

    JsonValue body;
    std::string error;
    if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
    const JsonValue &dry = body["dryRun"];
    std::vector<std::string> hide, show;
    bool valid = dry.type == JsonValue::Type::Null || dry.type == JsonValue::Type::Bool;
    for (const auto &wanted : {std::make_pair("hide", &hide), std::make_pair("show", &show)}) {
        const JsonValue &list = body[wanted.first];
        if (list.type == JsonValue::Type::Null) continue;
        if (list.type != JsonValue::Type::Array || list.items.size() > 500) { valid = false; continue; }
        for (const JsonValue &item : list.items) {
            if (!item.isString() || item.asString().empty() || item.asString().size() > 255) valid = false;
            else wanted.second->push_back(item.asString());
        }
    }
    if (!valid || (hide.empty() && show.empty())) {
        out = bad("hide and show are lists of folders as GET gives them, dryRun is true or false.");
        return true;
    }
    const bool dryRun = dry.type == JsonValue::Type::Bool && dry.boolean;
    StatusSnapshot status;
    if (!mayWrite(out, true, status)) return true;
    CurationFolders done;
    std::string unknown;
    const std::string system = found->system;
    result = curation_->setFolders(system, hide, show, dryRun, done, unknown);
    if (result == CurationResult::NoSuchFile) { out = problem(404, "not_found", "There is no such folder", unknown); return true; }
    if (result != CurationResult::Done) { out = refusal(result); return true; }
    if (!dryRun) {
        if (settings_.onDataChanged) settings_.onDataChanged();
        if (library_) library_->invalidate();
    }
    j.key("dryRun").value(dryRun);
    write(j, done, true);
    j.endObject();
    out = jsonResponse(j);
    return true;
}

bool Api::curationRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    if (p.size() < 4 || p[0] != "api" || p[1] != "v1" || p[2] != "library" || p[3] != "curation") return false;
    const bool list = p.size() == 4, targets = p.size() == 6 && p[5] == "targets", locate = p.size() == 6 && p[5] == "locate",
               forget = p.size() == 6 && p[5] == "forget";
    const bool edits = p.size() == 5 && p[4] == "edits", one = p.size() == 5 && !edits, merge = p.size() == 6 && p[5] == "merge",
               split = p.size() == 6 && p[5] == "split", undo = p.size() == 7 && p[4] == "edits" && p[6] == "undo";
    const bool suggestions = p.size() == 5 && p[4] == "suggestions", dismiss = p.size() == 7 && p[4] == "suggestions" && p[6] == "dismiss";
    const bool entry = one && !suggestions;
    const bool refs = p.size() == 7 && p[5] == "refs";
    const bool refresh = p.size() == 6 && p[5] == "refresh";
    const bool matches = p.size() == 6 && p[5] == "matches";
    if (!curation_ || (!refs && !refresh && !matches && !list && !targets && !locate && !forget && !edits && !one && !merge && !split && !undo && !dismiss)) {
        out = problem(404, "not_found", "There is nothing here");
        return true;
    }
    const bool post = locate || forget || merge || split || undo || dismiss, patch = entry && request.method == "PATCH";
    const char *method = post ? "POST" : "GET";
    if (!refs && !refresh && !matches && request.method != method && !patch) {
        out = problem(405, "invalid_request", std::string("This address answers ") + (entry ? "GET and PATCH" : method));
        out.headers.push_back({"Allow", entry ? "GET, PATCH" : method});
        return true;
    }
    long offset = 0, limit = 50;
    if ((list || targets || edits || suggestions) && (!number(request, "offset", 0, 1000000, offset) || !number(request, "limit", 1, 200, limit))) {
        out = bad("offset is 0 or more, limit 1 to 200.");
        return true;
    }

    if (suggestions) {
        const std::string kind = parameter(request, "kind"), system = parameter(request, "system"), dismissed = parameter(request, "dismissed");
        if ((!kind.empty() && kind != "merge" && kind != "split") || (!dismissed.empty() && dismissed != "true" && dismissed != "false")) {
            out = bad("kind is merge or split, dismissed true or false.");
            return true;
        }
        std::vector<CurationSuggestion> found;
        const CurationResult result = curation_->suggestions(found);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        long total = 0;
        for (const CurationSuggestion &s : found) {
            if ((!kind.empty() && s.kind != kind) || s.dismissed != (dismissed == "true")) continue;
            if (system.empty() ? s.hidden : systemIdOf(s.system) != system) continue;
            if (total++ < offset || total > offset + limit) continue;
            writeSuggestion(j, s);
        }
        j.endArray().key("total").value(total).key("offset").value(offset).key("limit").value(limit).endObject();
        out = jsonResponse(j);
        return true;
    }

    if (dismiss) {
        JsonValue body;
        std::string error;
        if (request.body.empty()) body.type = JsonValue::Type::Object;
        else if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        const JsonValue &wanted = body["dismissed"];
        if (wanted.type != JsonValue::Type::Null && wanted.type != JsonValue::Type::Bool) { out = bad("dismissed is true or false."); return true; }
        const bool away = wanted.type == JsonValue::Type::Null || wanted.boolean;
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        const CurationResult result = curation_->dismiss(p[5], away);
        if (result == CurationResult::NoSuchEntry) { out = problem(404, "not_found", "There is no such suggestion"); return true; }
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        JsonWriter j;
        j.beginObject().key("suggestionId").value(p[5]).key("dismissed").value(away).endObject();
        out = jsonResponse(j);
        return true;
    }

    if (refresh) {   // the GUI does the work and says where it stands (api/GameRefreshState.h)
        if (request.method != "GET" && request.method != "POST") {
            out = problem(405, "invalid_request", "This address answers GET and POST");
            out.headers.push_back({"Allow", "GET, POST"});
            return true;
        }
        CurationEntry found;
        const CurationResult result = curation_->entry(p[4], found);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        if (request.method == "GET") {
            out = Response();
            out.status = 200;
            out.body = readRefreshState(settings_.stageDir, found.entryId);
            out.headers.push_back({"Cache-Control", "no-store"});
            out.headers.push_back({"X-Content-Type-Options", "nosniff"});
            return true;
        }
        std::string args, wrong;
        if (!refreshArguments(request.body, found, args, wrong)) { out = bad(wrong); return true; }
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        askGui("refresh.start", args, out);
        return true;
    }

    if (matches) {   // the GUI searches and says where it stands (api/GameRefreshState.h)
        if (request.method != "GET" && request.method != "POST") {
            out = problem(405, "invalid_request", "This address answers GET and POST");
            out.headers.push_back({"Allow", "GET, POST"});
            return true;
        }
        CurationEntry found;
        const CurationResult result = curation_->entry(p[4], found);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        if (request.method == "GET") {
            out = Response();
            out.status = 200;
            out.body = readMatchState(settings_.stageDir, found.entryId);
            out.headers.push_back({"Cache-Control", "no-store"});
            out.headers.push_back({"X-Content-Type-Options", "nosniff"});
            return true;
        }
        JsonValue body;
        std::string error;
        if (request.body.empty()) body.type = JsonValue::Type::Object;
        else if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        const std::string source = body["source"].asString(), platform = body["platform"].asString(), query = body["q"].asString();
        if (source != "screenscraper" && source != "thegamesdb") { out = bad("source is screenscraper or thegamesdb."); return true; }
        if ((body["platform"].type != JsonValue::Type::Null && platform != "any") || (body["q"].type != JsonValue::Type::Null && !body["q"].isString()) ||
            query.size() > 120) {
            out = bad("q is a text of up to 120 characters, platform is any or left out.");
            return true;
        }
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        JsonWriter j;
        j.beginObject().key("entryId").value(found.entryId).key("system").value(found.system).key("path").value(refreshPath(found))
            .key("source").value(source).key("query").value(query).key("anyPlatform").value(platform == "any").endObject();
        askGui("matches.start", j.str(), out);
        return true;
    }

    if (refs) {
        const bool remove = request.method == "DELETE";
        if (request.method != "PUT" && !remove) {
            out = problem(405, "invalid_request", "This address answers PUT and DELETE");
            out.headers.push_back({"Allow", "PUT, DELETE"});
            return true;
        }
        const bool screenScraper = p[6] == "screenscraper";
        if (!screenScraper && p[6] != "thegamesdb") {
            out = problem(404, "not_found", "There is no such source", "A reference can be set for screenscraper and thegamesdb.");
            return true;
        }
        CurationChange change;
        long platformId = 0, gameId = 0;
        if (remove) {
            const std::string dry = parameter(request, "dryRun");
            if ((!dry.empty() && dry != "true" && dry != "false") || !number(request, "rev", 0, 1000000000, change.rev)) {
                out = bad("dryRun is true or false, rev a number from a game.");
                return true;
            }
            change.dryRun = dry == "true";
        } else {
            JsonValue body;
            std::string error;
            if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
            const JsonValue &dry = body["dryRun"];
            if ((dry.type != JsonValue::Type::Null && dry.type != JsonValue::Type::Bool) || !whole(body["rev"], change.rev)) {
                out = bad("dryRun is true or false, rev a number from a game.");
                return true;
            }
            change.dryRun = dry.type == JsonValue::Type::Bool && dry.boolean;
            if (body["none"].type == JsonValue::Type::Bool && body["none"].boolean) {
                gameId = -1;   // the source does not have this game
            } else if (screenScraper ? !referenceIn(body, platformId, gameId) : !whole(body["gameId"], gameId) || gameId <= 0) {
                out = bad(screenScraper ? "Send {\"url\": \"<the game's page on screenscraper.fr, with plateforme and gameid>\"}, {\"platformId\": <number>, \"gameId\": <number>} or {\"none\": true}."
                                        : "Send {\"gameId\": <number>} or {\"none\": true}.");
                return true;
            }
        }
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        CurationOutcome done;
        const CurationResult result = curation_->reference(p[4], p[6], platformId, gameId, change, done);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        if (!change.dryRun && !done.batch.empty()) {
            if (settings_.onDataChanged) settings_.onDataChanged();
            if (library_) library_->invalidate();
        }
        out = changeResponse(change.dryRun, done, false);
        return true;
    }

    if (one && !patch) {
        CurationEntry found;
        const CurationResult result = curation_->entry(p[4], found);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        JsonWriter j;
        writeEntry(j, found);
        out = jsonResponse(j);
        return true;
    }

    if (edits) {
        std::vector<CurationEdit> found;
        long total = 0;
        const CurationResult result = curation_->edits(parameter(request, "entryId"), offset, limit, found, total);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        for (const CurationEdit &e : found) {
            j.beginObject().key("batchId").value(e.batch).key("kind").value(e.kind).key("actor").value(e.actor).key("entryId").value(e.entryId);
            if (!e.otherId.empty()) j.key("otherEntryId").value(e.otherId);
            if (e.kind == "rename" || e.kind == "reference") j.key("before").value(e.before).key("after").value(e.after);
            if (e.kind == "preferred") j.key("before").value(lastPart(e.before)).key("after").value(lastPart(e.after));
            j.key("at").value(e.at).key("undone").value(e.undone).endObject();
        }
        j.endArray().key("total").value(total).key("offset").value(offset).key("limit").value(limit).endObject();
        out = jsonResponse(j);
        return true;
    }

    if (patch || merge || split || undo) {
        JsonValue body;
        std::string error;
        if (undo && request.body.empty()) body.type = JsonValue::Type::Object;
        else if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        CurationChange change;
        const JsonValue &dry = body["dryRun"];
        if ((dry.type != JsonValue::Type::Null && dry.type != JsonValue::Type::Bool) || !whole(body["rev"], change.rev) || !whole(body["addRev"], change.addRev)) {
            out = bad("dryRun is true or false; rev and addRev are numbers from a game.");
            return true;
        }
        change.dryRun = dry.type == JsonValue::Type::Bool && dry.boolean;

        const JsonValue &name = body["name"];
        std::string added;
        std::vector<long long> fileIds;
        bool named = false, chosen = false;
        long preferred = 0;   // 0: no choice
        if (patch) {
            for (const auto &member : body.members) {
                named = named || member.first == "name";
                chosen = chosen || member.first == "preferredFile";
            }
            const JsonValue &file = body["preferredFile"];
            const bool wrongName = named && !name.isString() && name.type != JsonValue::Type::Null;
            const bool wrongFile = chosen && (!whole(file, preferred) || (file.type != JsonValue::Type::Null && preferred == 0));
            if (named == chosen || wrongName || wrongFile) {
                out = bad("Send one of the two: {\"name\": \"<title>\" or null} or {\"preferredFile\": <fileId> or null}.");
                return true;
            }
        } else if (merge) {
            added = body["add"].isString() ? body["add"].asString() : std::string();
            if (added.empty()) { out = bad("Send {\"add\": \"<entryId>\"}: the game to add to this one."); return true; }
        } else if (split) {
            bool valid = body["fileIds"].isArray() && !body["fileIds"].items.empty() && (name.isString() || name.type == JsonValue::Type::Null);
            if (valid)
                for (const JsonValue &item : body["fileIds"].items) {
                    long id = 0;
                    valid = valid && item.isNumber() && whole(item, id);
                    fileIds.push_back(id);
                }
            if (!valid) { out = bad("Send {\"fileIds\": [<numbers>]}, optionally \"name\"."); return true; }
        }

        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        const std::string wanted = name.isString() ? name.asString() : std::string();
        CurationOutcome done;
        const CurationResult result = patch ? (chosen ? curation_->prefer(p[4], preferred, change, done) : curation_->rename(p[4], wanted, change, done))
                                      : merge ? curation_->merge(p[4], added, change, done)
                                      : split ? curation_->split(p[4], fileIds, wanted, change, done)
                                              : curation_->undo(p[5], change, done);
        if (result != CurationResult::Done) { out = refusal(result); return true; }
        if (!change.dryRun && !done.batch.empty()) {
            if (settings_.onDataChanged) settings_.onDataChanged();
            if (library_) library_->invalidate();   // before the answer: it names versions by the ids as they are now
        }
        if (chosen && preferred > 0) done.warnings = choiceWarnings(done.entry, preferred);
        out = changeResponse(change.dryRun, done, merge, chosen);
        return true;
    }

    if (list) {
        const std::string wanted = parameter(request, "state"), system = parameter(request, "system");
        if (!wanted.empty() && wanted != "missing" && wanted != "offline" && wanted != "ambiguous" && wanted != "proposal") {
            out = bad("state is missing, offline, ambiguous or proposal.");
            return true;
        }
        CurationState state;
        if (!curation_->state(state)) { out = databaseOff(); return true; }
        if (state.recovered) {   // the GUI shows them again
            if (settings_.onDataChanged) settings_.onDataChanged();
            if (library_) library_->invalidate();
        }
        JsonWriter j;
        j.beginObject().key("recovered").value(state.recovered).key("fingerprints").beginObject().key("taken").value(state.fingerprints).key("files").value(state.files).endObject();
        j.key("items").beginArray();
        long total = 0;
        for (const CurationItem &item : state.items) {
            if ((!wanted.empty() && item.state != wanted) || (!system.empty() && item.system != system)) continue;
            if (total++ < offset || total > offset + limit) continue;
            j.beginObject().key("entryId").value(item.entryId).key("fileId").value(long(item.fileId)).key("system").value(item.system)
                .key("title").value(item.title).key("path").value(item.path).key("state").value(item.state).key("userData").value(item.userData);
            j.key("candidates").beginArray();
            for (const CurationCandidate &c : item.candidates) j.beginObject().key("path").value(c.path).key("reason").value(c.reason).endObject();
            j.endArray().endObject();
        }
        j.endArray().key("total").value(total).key("offset").value(offset).key("limit").value(limit).endObject();
        out = jsonResponse(j);
        return true;
    }

    const std::string entryId = p[4];
    if (targets) {
        std::vector<CurationTarget> found;
        if (!curation_->targets(entryId, parameter(request, "q"), limit, found)) { out = problem(404, "not_found", "There is no such entry"); return true; }
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        for (const CurationTarget &t : found) j.beginObject().key("path").value(t.path).key("title").value(t.title).key("userData").value(t.userData).endObject();
        j.endArray().endObject();
        out = jsonResponse(j);
        return true;
    }

    if (forget) {
        JsonValue body;
        std::string error;
        if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
        const JsonValue &dry = body["dryRun"];
        if (body["fileId"].type != JsonValue::Type::Number || (dry.type != JsonValue::Type::Null && dry.type != JsonValue::Type::Bool)) {
            out = bad("Send {\"fileId\": <number>}, optionally \"dryRun\": true.");
            return true;
        }
        const bool dryRun = dry.type == JsonValue::Type::Bool && dry.boolean;
        StatusSnapshot status;
        if (!mayWrite(out, true, status)) return true;
        const long long fileId = static_cast<long long>(body["fileId"].number);
        CurationForgotten done;
        switch (curation_->forget(entryId, fileId, dryRun, done)) {
            case ForgetResult::Done: break;
            case ForgetResult::NoSuchFile: out = problem(404, "not_found", "There is no such entry"); return true;
            case ForgetResult::NotLost: out = problem(409, "not_lost", "This file is not missing", "It is on the card. Read the lost games again."); return true;
            case ForgetResult::Unavailable: out = databaseOff(); return true;
            case ForgetResult::Failed: out = problem(500, "internal_error", "The entry could not be removed"); return true;
        }
        if (!dryRun && settings_.onDataChanged) settings_.onDataChanged();
        if (!dryRun && library_) library_->invalidate();
        JsonWriter j;
        j.beginObject().key("forgotten").value(!dryRun).key("dryRun").value(dryRun).key("entryId").value(entryId).key("fileId").value(long(fileId))
            .key("gameRemoved").value(done.gameRemoved).key("userData").value(done.userData).key("listEntriesRemoved").value(done.listEntries).endObject();
        out = jsonResponse(j);
        return true;
    }

    JsonValue body;
    std::string error;
    if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad("The body must be a JSON object."); return true; }
    if (body["fileId"].type != JsonValue::Type::Number || !body["path"].isString() || body["path"].asString().empty()) {
        out = bad("Send {\"fileId\": <number>, \"path\": \"<file>\"}, optionally \"dryRun\": true.");
        return true;
    }
    const bool dryRun = body["dryRun"].type == JsonValue::Type::Bool && body["dryRun"].boolean;
    StatusSnapshot status;
    if (!mayWrite(out, true, status)) return true;
    const long long fileId = static_cast<long long>(body["fileId"].number);
    const std::string path = body["path"].asString();
    switch (curation_->locate(entryId, fileId, path, dryRun)) {
        case LocateResult::Done: break;
        case LocateResult::NoSuchFile: out = problem(404, "not_found", "There is no such entry"); return true;
        case LocateResult::NoSuchTarget: out = problem(404, "no_such_file", "The library does not list this file", "Scan the library first, then take a path from the targets call."); return true;
        case LocateResult::NotLost: out = problem(409, "not_lost", "This file is not missing"); return true;
        case LocateResult::OtherSystem: out = problem(409, "other_system", "The file belongs to another system"); return true;
        case LocateResult::TargetInUse: out = problem(409, "target_in_use", "That file's game is in use", "It has favorites, playlists or a chosen version of its own."); return true;
        case LocateResult::Unavailable: out = databaseOff(); return true;
    }
    if (!dryRun && settings_.onDataChanged) settings_.onDataChanged();
    if (!dryRun && library_) library_->invalidate();
    JsonWriter j;
    j.beginObject().key("located").value(!dryRun).key("dryRun").value(dryRun).key("entryId").value(entryId).key("path").value(path).endObject();
    out = jsonResponse(j);
    return true;
}

}  // namespace api
