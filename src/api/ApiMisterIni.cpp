#include <algorithm>
#include <cstdlib>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/Hash.h"
#include "api/IniSource.h"
#include "api/JsonWriter.h"
#include "app/settings/mister/IniCatalog.h"

// GET and PUT /mister/ini (the file as text), GET and PATCH /mister/settings (the settings the GUI's MiSTer pages offer, with their explanations).
// The writes use the writer and the guard of Settings → System → MiSTer: a backup first, the file read back, the old file kept for the 30 seconds after the
// next restart. Nothing here restarts the MiSTer: the user does, at the device.

namespace api {
namespace {

using namespace patsgui::mister;

Response jsonOk(const JsonWriter &j) {
    Response r;
    r.status = 200;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

Response bad(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

std::string hashOf(const std::string &text) {
    Sha256 h;
    h.update(text.data(), text.size());
    return h.finish();
}

void writePending(JsonWriter &j, const IniPending &p) {
    j.key("pending").beginObject().key("state").value(p.state);
    if (p.state == "confirming") j.key("secondsLeft").value(p.secondsLeft);
    j.endObject();
}

const char *groupId(Group g) {
    switch (g) {
        case Group::Video: return "video";
        case Group::Hdmi: return "hdmi";
        case Group::Color: return "color";
        case Group::Filters: return "filters";
        case Group::Audio: return "audio";
        case Group::Menu: return "menu";
        case Group::Startup: return "startup";
        case Group::Input: return "input";
        case Group::Bluetooth: return "bluetooth";
        case Group::Advanced: return "advanced";
    }
    return "advanced";
}

// The groups that make sense for one core (the GUI's rule: start-up, menu, Bluetooth and advanced settings only apply globally).
bool groupForCore(Group g) {
    return g == Group::Video || g == Group::Hdmi || g == Group::Color || g == Group::Filters || g == Group::Audio || g == Group::Input;
}

const char *kindName(Kind k) {
    switch (k) {
        case Kind::Choice: return "choice";
        case Kind::Switch: return "switch";
        case Kind::Number: return "number";
        case Kind::Text: return "text";
    }
    return "text";
}

bool wholeNumber(const std::string &text, long &out) {
    if (text.empty() || text.size() > 9) return false;
    size_t i = text[0] == '-' ? 1 : 0;
    if (i == text.size()) return false;
    for (size_t k = i; k < text.size(); ++k) if (text[k] < '0' || text[k] > '9') return false;
    out = std::atol(text.c_str());
    return true;
}

// The same form checks the GUI makes before it writes a value; "" when the value is fine, else the sentence.
std::string checkValue(const Option &o, const std::string &value) {
    if (value.empty() || value.find_first_of("\r\n;#") != std::string::npos || value.front() == ' ' || value.back() == ' ')
        return "A value is one line without ';' or '#' and without blanks at either end.";
    switch (o.kind) {
        case Kind::Switch:
            if (value != "0" && value != "1") return "This is a switch: 0 (off) or 1 (on).";
            break;
        case Kind::Number: {
            long n = 0;
            if (!wholeNumber(value, n) || n < o.min || n > o.max) return "This is a whole number from " + std::to_string(o.min) + " to " + std::to_string(o.max) + ".";
            break;
        }
        case Kind::Choice:
            if (!choiceFor(o, value)) {
                std::string all;
                for (int i = 0; i < o.choiceCount; ++i) all += (i ? ", " : "") + std::string(o.choices[i].value);
                return "This setting accepts: " + all + ".";
            }
            break;
        case Kind::Text:
            return "This setting is free text. Change it with PUT /mister/ini.";
    }
    return std::string();
}

}  // namespace

bool Api::iniRoute(const Request &request, Response &out) {
    const bool file = request.path == "/api/v1/mister/ini", settings = request.path == "/api/v1/mister/settings";
    if (!file && !settings) return false;
    if (!ini_) { out = problem(404, "not_found", "There is nothing here"); return true; }
    const bool writing = request.method == (file ? "PUT" : "PATCH");
    if (request.method != "GET" && !writing) {
        const char *allowed = file ? "GET, PUT" : "GET, PATCH";
        out = problem(405, "invalid_request", std::string("This address answers ") + allowed);
        out.headers.push_back({"Allow", allowed});
        return true;
    }
    StatusSnapshot status;
    if (writing && !mayWrite(out, true, status)) return true;

    std::string content, error;
    if (!ini_->read(content, error)) { out = problem(500, "read_failed", "MiSTer.ini could not be read", error); return true; }

    if (file && !writing) {
        JsonWriter j;
        j.beginObject().key("content").value(content).key("sha256").value(hashOf(content)).key("sizeBytes").value((long long)content.size()).key("sections").beginArray();
        for (const std::string &s : IniEdit::sections(content)) j.value(s);
        j.endArray();
        writePending(j, ini_->pending());
        j.endObject();
        out = jsonOk(j);
        return true;
    }

    if (file) {   // PUT
        JsonValue body;
        std::string why;
        if (!parseJson(request.body, body, why) || !body.isObject() || !body["content"].isString()) { out = bad("Send {\"content\": \"<the whole MiSTer.ini>\", \"expectedSha256\": \"<optional>\"}."); return true; }
        if (body["expectedSha256"].isString() && body["expectedSha256"].asString() != hashOf(content)) {
            out = problem(409, "conflict", "MiSTer.ini changed since you read it", "Read it again (GET /mister/ini, or get_mister_ini) and send your change on top of that.");
            return true;
        }
        const std::string text = body["content"].asString();
        bool changed = false;
        if (!ini_->writeContent(text, changed, error)) { out = problem(409, "refused", "MiSTer.ini was not changed", error); return true; }
        std::string after;
        ini_->read(after, error);
        if (changed && settings_.onDataChanged) settings_.onDataChanged();
        JsonWriter j;
        j.beginObject().key("changed").value(changed).key("sha256").value(hashOf(after)).key("restartRequired").value(changed);
        writePending(j, ini_->pending());
        j.endObject();
        out = jsonOk(j);
        return true;
    }

    // /mister/settings
    std::string section = "MiSTer";
    bool core = [&] {
        const auto it = request.query.find("section");
        if (it == request.query.end() || it->second.empty() || it->second == "MiSTer") return false;
        section = it->second;
        return true;
    }();
    if (core && !IniEdit::validSection(section)) { out = bad("section is a core's name such as SNES, or arcade."); return true; }

    if (writing) {   // PATCH
        JsonValue body;
        std::string why;
        if (!parseJson(request.body, body, why) || !body.isObject() || !body["changes"].isArray() || body["changes"].items.empty() || body["changes"].items.size() > 100) {
            out = bad("Send {\"changes\": [{\"key\": \"video_mode\", \"value\": \"8\"}, {\"key\": \"vsync_adjust\", \"unset\": true, \"section\": \"SNES\"}]} with 1 to 100 changes.");
            return true;
        }
        if (!core && body["section"].isString() && !body["section"].asString().empty() && body["section"].asString() != "MiSTer") {   // MCP sends it in the body
            section = body["section"].asString();
            if (!IniEdit::validSection(section)) { out = bad("section is a core's name such as SNES, or arcade."); return true; }
            core = true;
        }
        std::vector<IniEdit::Change> edits;
        for (const JsonValue &c : body["changes"].items) {
            if (!c.isObject() || !c["key"].isString()) { out = bad("Every change needs a key."); return true; }
            const std::string key = c["key"].asString();
            const Option *option = find(key);
            if (!option) { out = bad("'" + key + "' is not a setting this API changes. Use PUT /mister/ini for any other line."); return true; }
            IniEdit::Change e;
            e.key = key;
            e.section = c["section"].isString() && c["section"].asString() != "MiSTer" ? c["section"].asString() : std::string();
            if (e.section.empty() && core) e.section = section;
            if (!e.section.empty() && (!IniEdit::validSection(e.section) || !groupForCore(option->group))) {
                out = bad("'" + key + "' cannot be set for a single core; it applies to every core.");
                return true;
            }
            e.unset = c["unset"].type == JsonValue::Type::Bool && c["unset"].boolean;
            if (!e.unset) {
                if (!c["value"].isString()) { out = bad("Give the value of '" + key + "' as a string (\"1\"), or \"unset\": true."); return true; }
                e.value = c["value"].asString();
                const std::string problemText = checkValue(*option, e.value);
                if (!problemText.empty()) { out = bad(key + ": " + problemText); return true; }
            }
            edits.push_back(e);
        }
        bool changed = false;
        if (!ini_->writeChanges(edits, changed, error)) { out = problem(409, "refused", "MiSTer.ini was not changed", error); return true; }
        if (changed && settings_.onDataChanged) settings_.onDataChanged();
        JsonWriter j;
        j.beginObject().key("applied").value((long long)edits.size()).key("changed").value(changed).key("restartRequired").value(changed);
        writePending(j, ini_->pending());
        j.endObject();
        out = jsonOk(j);
        return true;
    }

    // GET /mister/settings
    const std::set<std::string> known = ini_->knownKeys();
    const std::map<std::string, std::string> global = IniEdit::read(content, "MiSTer"), mine = IniEdit::read(content, section);
    JsonWriter j;
    j.beginObject().key("section").value(section).key("scope").value(core ? "core" : "global");
    if (core) j.key("inFile").value([&] { for (const std::string &s : IniEdit::sections(content)) if (s == section) return true; return false; }());
    writePending(j, ini_->pending());
    j.key("groups").beginArray();
    for (int g = int(Group::Video); g <= int(Group::Advanced); ++g) {
        if (core && !groupForCore(Group(g))) continue;
        j.beginObject().key("id").value(groupId(Group(g))).key("name").value(groupName(Group(g))).key("help").value(groupHelp(Group(g))).endObject();
    }
    j.endArray().key("items").beginArray();
    int count = 0;
    const Option *all = options(count);
    for (int i = 0; i < count; ++i) {
        const Option &o = all[i];
        if (core && !groupForCore(o.group)) continue;
        const auto value = mine.find(o.key);
        j.beginObject().key("key").value(o.key).key("group").value(groupId(o.group)).key("name").value(o.name).key("help").value(o.help).key("advice").value(o.advice)
            .key("kind").value(kindName(o.kind)).key("default").value(o.def);
        if (o.kind == Kind::Number) { j.key("min").value(o.min).key("max").value(o.max); if (o.unit && *o.unit) j.key("unit").value(o.unit); }
        if (o.kind == Kind::Choice) {
            j.key("choices").beginArray();
            for (int c = 0; c < o.choiceCount; ++c) j.beginObject().key("value").value(o.choices[c].value).key("label").value(o.choices[c].label).endObject();
            j.endArray();
        }
        j.key("risky").value(o.risky);
        if (o.warning && *o.warning) j.key("warning").value(o.warning);
        j.key("knownToMain").value(known.empty() || known.count(o.key) > 0).key("editable").value(o.kind != Kind::Text);
        j.key("state").value(value == mine.end() ? "default" : "set").key("value");
        if (value == mine.end()) j.null(); else j.value(value->second);
        if (core) {
            const auto g = global.find(o.key);
            j.key("globalValue");
            if (g == global.end()) j.null(); else j.value(g->second);
        }
        j.endObject();
    }
    j.endArray();
    if (!core) {
        j.key("sections").beginArray();
        std::vector<std::string> names = ini_->coreNames();
        for (const char *extra : {"arcade", "arcade_vertical"}) names.push_back(extra);
        std::vector<std::string> inFile = IniEdit::sections(content);
        for (const std::string &s : inFile) if (s != "MiSTer" && std::find(names.begin(), names.end(), s) == names.end()) names.push_back(s);
        std::sort(names.begin(), names.end());
        for (const std::string &n : names) {
            const bool arcade = n == "arcade" || n == "arcade_vertical";
            j.beginObject().key("name").value(n).key("arcade").value(arcade).key("inFile").value(std::find(inFile.begin(), inFile.end(), n) != inFile.end()).endObject();
        }
        j.endArray();
    }
    j.endObject();
    out = jsonOk(j);
    return true;
}

}  // namespace api
