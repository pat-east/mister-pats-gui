#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/JsonWriter.h"
#include "api/KeyInput.h"

// GET /controller (the connected controllers and the keyboard), GET /controller/{id}, POST /controller/{id}/press (Allow control).

namespace api {
namespace {

constexpr size_t kMaxStrokes = 16;
constexpr long kMaxHoldMs = 2000, kMaxGapMs = 2000, kMaxTotalMs = 6000;

Response jsonOk(const JsonWriter &j) {
    Response r;
    r.status = 200;
    r.body = j.str();
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    return r;
}

Response bad(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

bool number(const JsonValue &v, long minimum, long maximum, long &out) {
    if (v.type != JsonValue::Type::Number || v.number != double(long(v.number)) || v.number < double(minimum) || v.number > double(maximum)) return false;
    out = long(v.number);
    return true;
}

// "ctrl+alt+f12" -> the codes, modifiers first as written.
bool parseStroke(const std::string &text, std::vector<int> &codes, std::string &error) {
    size_t from = 0;
    while (true) {
        const size_t plus = text.find('+', from);
        std::string name = text.substr(from, plus == std::string::npos ? std::string::npos : plus - from);
        for (char &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        int code = 0;
        if (!keyCodeOf(name, code)) { error = "\"" + name + "\" is not a key name. GET /controller lists them."; return false; }
        codes.push_back(code);
        if (plus == std::string::npos) return true;
        from = plus + 1;
    }
}

}  // namespace

namespace {

void writeKeyboard(JsonWriter &j, bool available, bool details) {
    j.beginObject().key("id").value("keyboard").key("kind").value("keyboard").key("name").value("Keyboard").key("virtual").value(true).key("available").value(available);
    if (details) {
        j.key("keys").beginArray();
        for (const std::string &n : keyNames()) j.value(n);
        j.endArray().key("aliases").beginArray();
        for (const KeyAlias &a : keyAliases()) j.beginObject().key("name").value(a.name).key("key").value(a.key).key("meaning").value(a.meaning).endObject();
        j.endArray().key("limits").beginObject().key("maxKeys").value((long)kMaxStrokes).key("maxHoldMs").value(kMaxHoldMs).key("maxGapMs").value(kMaxGapMs)
            .key("maxTotalMs").value(kMaxTotalMs).endObject();
    }
    j.endObject();
}

void writePad(JsonWriter &j, const PadInfo &p) {
    j.beginObject().key("id").value(p.id).key("kind").value("gamepad").key("name").value(p.name).key("virtual").value(false)
        .key("vendorId").value((long)p.vendor).key("productId").value((long)p.product).key("buttons").beginArray();
    for (const std::string &b : p.buttons) j.value(b);
    j.endArray().endObject();
}

// "a+start" or "up" or "0x132" on this pad: the codes, as written. A name the pad does not have is refused.
bool parsePadStroke(const std::string &text, const PadInfo &pad, std::vector<int> &codes, std::string &error) {
    size_t from = 0;
    while (true) {
        const size_t plus = text.find('+', from);
        std::string name = text.substr(from, plus == std::string::npos ? std::string::npos : plus - from);
        for (char &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        int code = 0;
        if (!padButtonCodeOf(name, code)) { error = "\"" + name + "\" is not a button name. GET /controller/{id} lists the ones this controller has."; return false; }
        bool raw = name.compare(0, 2, "0x") == 0, has = raw;
        for (const std::string &b : pad.buttons) if (b == name) has = true;
        if (!has) { error = pad.name + " has no button \"" + name + "\". GET /controller/{id} lists the ones it has."; return false; }
        codes.push_back(code);
        if (plus == std::string::npos) return true;
        from = plus + 1;
    }
}

}  // namespace

bool Api::controllerRoute(const Request &request, Response &out) {
    static const std::string prefix = "/api/v1/controller";
    if (request.path.compare(0, prefix.size(), prefix) != 0) return false;
    const std::string rest = request.path.substr(prefix.size());
    if (!rest.empty() && rest[0] != '/') return false;
    std::string id, action;
    if (!rest.empty()) {
        const size_t next = rest.find('/', 1);
        id = rest.substr(1, next == std::string::npos ? std::string::npos : next - 1);
        if (next != std::string::npos) action = rest.substr(next + 1);
        if (id.empty() || (!action.empty() && action != "press")) { out = problem(404, "not_found", "There is nothing here"); return true; }
    }
    const bool press = action == "press";
    const char *allowed = press ? "POST" : "GET";
    if (request.method != allowed) {
        out = problem(405, "invalid_request", std::string("This address only answers ") + allowed);
        out.headers.push_back({"Allow", allowed});
        return true;
    }
    const bool available = keys_ && keys_->available();
    const std::vector<PadInfo> pads = keys_ ? keys_->pads() : std::vector<PadInfo>();
    const PadInfo *pad = nullptr;
    for (const PadInfo &p : pads) if (p.id == id) pad = &p;
    if (!id.empty() && id != "keyboard" && !pad) { out = problem(404, "not_found", "There is no such controller"); return true; }

    if (!press) {
        JsonWriter j;
        if (id.empty()) {
            j.beginObject().key("items").beginArray();
            writeKeyboard(j, available, false);
            for (const PadInfo &p : pads) writePad(j, p);
            j.endArray().endObject();
        } else if (id == "keyboard") writeKeyboard(j, available, true);
        else writePad(j, *pad);
        out = jsonOk(j);
        return true;
    }

    StatusSnapshot status;
    if (!mayWrite(out, true, status)) return true;
    const bool isPad = id != "keyboard";
    JsonValue body;
    std::string error;
    if (!parseJson(request.body, body, error) || !body.isObject()) { out = bad(isPad ? "Send a JSON object like {\"buttons\":[\"a\"]}." : "Send a JSON object like {\"keys\":[\"space\"]}."); return true; }
    std::vector<KeyStroke> strokes;
    long holdMs = 80, gapMs = 120;
    if (body["holdMs"].type != JsonValue::Type::Null && !number(body["holdMs"], 10, kMaxHoldMs, holdMs)) { out = bad("holdMs is a number from 10 to 2000."); return true; }
    if (body["gapMs"].type != JsonValue::Type::Null && !number(body["gapMs"], 0, kMaxGapMs, gapMs)) { out = bad("gapMs is a number from 0 to 2000."); return true; }
    std::vector<std::string> names;
    const char *list = isPad ? "buttons" : "keys", *single = isPad ? "button" : "key";
    if (body[list].type != JsonValue::Type::Null) {
        if (body[list].type != JsonValue::Type::Array) { out = bad(std::string(list) + " is a list of names."); return true; }
        for (const JsonValue &k : body[list].items) {
            if (k.type != JsonValue::Type::String) { out = bad(std::string(list) + " is a list of names."); return true; }
            names.push_back(k.text);
        }
    } else if (body[single].type == JsonValue::Type::String) {
        names.push_back(body[single].text);
    }
    if (names.empty() || names.size() > kMaxStrokes) { out = bad(std::string("Send 1 to 16 names in ") + list + ", or one in " + single + "."); return true; }
    for (const std::string &n : names) {
        KeyStroke s;
        s.holdMs = int(holdMs);
        s.gapMs = int(gapMs);
        if (isPad ? !parsePadStroke(n, *pad, s.codes, error) : !parseStroke(n, s.codes, error)) { out = bad(error); return true; }
        strokes.push_back(std::move(s));
    }
    if (long(strokes.size()) * (holdMs + gapMs) > kMaxTotalMs) { out = bad("The keys would take longer than 6 seconds; send fewer or shorten holdMs and gapMs."); return true; }
    if (!keys_ || !keys_->available()) { out = problem(502, "input_failed", "This MiSTer cannot send key presses", "There is no virtual input device (/dev/uinput)."); return true; }

    std::unique_lock<std::mutex> lock(keysMutex_, std::try_to_lock);
    if (!lock.owns_lock()) { out = problem(409, "busy", "Keys are being sent already"); return true; }
    const bool sent = isPad ? keys_->sendPad(*pad, strokes, error) : keys_->send(strokes, error);
    if (!sent) { out = problem(502, "input_failed", isPad ? "The buttons could not be sent" : "The keys could not be sent", error); return true; }
    JsonWriter j;
    j.beginObject().key("sent").value((long)strokes.size()).endObject();
    out = jsonOk(j);
    return true;
}

}  // namespace api
