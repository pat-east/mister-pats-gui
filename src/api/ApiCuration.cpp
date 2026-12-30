#include <cstdlib>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/CurationStore.h"
#include "api/JsonWriter.h"

// /library/curation: the games whose file is gone or in doubt, and `locate` (docs/openapi.yaml, tag Curation).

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

Response databaseOff() { return Api::problem(409, "database_off", "This needs the database", "The GUI works from its text files at the moment."); }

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

}  // namespace

bool Api::curationRoute(const Request &request, Response &out) {
    const std::vector<std::string> p = parts(request.path);
    if (p.size() < 4 || p[0] != "api" || p[1] != "v1" || p[2] != "library" || p[3] != "curation") return false;
    const bool list = p.size() == 4, targets = p.size() == 6 && p[5] == "targets", locate = p.size() == 6 && p[5] == "locate";
    if (!curation_ || (!list && !targets && !locate)) { out = problem(404, "not_found", "There is nothing here"); return true; }
    const char *method = locate ? "POST" : "GET";
    if (request.method != method) {
        out = problem(405, "invalid_request", std::string("This address answers ") + method);
        out.headers.push_back({"Allow", method});
        return true;
    }
    long offset = 0, limit = 50;
    if (!locate && (!number(request, "offset", 0, 1000000, offset) || !number(request, "limit", 1, 200, limit))) {
        out = bad("offset is 0 or more, limit 1 to 200.");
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
        JsonWriter j;
        j.beginObject().key("fingerprints").beginObject().key("taken").value(state.fingerprints).key("files").value(state.files).endObject();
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
