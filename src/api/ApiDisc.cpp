#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "MiniJson.h"
#include "api/ApiCore.h"
#include "api/JsonWriter.h"

// The inserted disc (docs/API.md): the GUI says which disc is in the drive, this file adds what the Disc tab has already stored for it on the card
// (<discCacheDir>/<artworkId>/, written by DiscArtworkService). Nothing here asks the network.

namespace api {
namespace {

// ApiGui.cpp has a full one; this one only sees the flat disc object.
void writeFlat(JsonWriter &j, const JsonValue &v) {
    if (v.type == JsonValue::Type::Bool) j.value(v.boolean);
    else if (v.type == JsonValue::Type::Number) j.value(long(v.number));
    else if (v.type == JsonValue::Type::String) j.value(v.text);
    else j.null();
}

// The id is a folder name below discCacheDir: nothing that could leave it.
bool safeId(const std::string &id) {
    return !id.empty() && id.size() <= 200 && id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
}

struct Picture {
    std::string path;
    long long size = 0, modified = 0;
};

bool pictureAt(const std::string &path, Picture &out) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > (8 << 20)) return false;
    out = {path, (long long)(st.st_size), (long long)(st.st_mtime)};
    return true;
}

// The screenshots that are there, in order: n of the route counts these.
std::vector<Picture> screenshotsIn(const std::string &directory) {
    std::vector<Picture> out;
    for (int i = 1; i <= 4; ++i) {
        Picture p;
        if (pictureAt(directory + "/screenshot-" + std::to_string(i) + ".jpg", p)) out.push_back(p);
    }
    return out;
}

bool readJson(const std::string &path, JsonValue &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream all;
    all << in.rdbuf();
    const std::string text = all.str();
    std::string error;
    return text.size() <= (1 << 20) && parseJson(text, out, error) && out.isObject();
}

std::string textOf(const JsonValue &object, const char *key) {
    const JsonValue &v = object[key];
    return v.isString() ? v.text : std::string();
}

}  // namespace

bool Api::discRoute(const std::vector<std::string> &p, const Request &request, Response &out) {
    const bool state = p.size() == 3;
    const bool boxart = p.size() == 5 && p[3] == "artworks" && p[4] == "boxart";
    const bool screenshot = p.size() == 6 && p[3] == "artworks" && p[4] == "screenshots";
    if (!state && !boxart && !screenshot) return false;
    if (request.method != "GET") {
        out = problem(405, "invalid_request", "This address answers GET");
        out.headers.push_back({"Allow", "GET"});
        return true;
    }
    int number = 0;
    if (!state) {
        const auto size = request.query.find("size");
        if (size != request.query.end() && size->second != "small" && size->second != "grid" && size->second != "home" && size->second != "detail") {
            out = problem(400, "invalid_request", "The request is not valid", "size must be small, grid, home or detail.");
            return true;
        }
        if (screenshot) {
            if (p[5].size() != 1 || p[5][0] < '1' || p[5][0] > '4') { out = problem(400, "invalid_request", "The request is not valid", "The screenshot number is 1 to 4."); return true; }
            number = p[5][0] - '0';
        }
    }

    askGui("disc.get", "{}", out);
    if (out.status != 200) return true;
    JsonValue disc;
    std::string error;
    if (!parseJson(out.body, disc, error) || !disc.isObject()) return true;
    const std::string id = textOf(disc, "artworkId");
    const std::string directory = safeId(id) && !settings_.discCacheDir.empty() ? settings_.discCacheDir + "/" + id : std::string();

    if (!state) {
        Picture found;
        bool have = false;
        if (!directory.empty()) {
            if (boxart) have = pictureAt(directory + "/boxart.jpg", found);
            else {
                const std::vector<Picture> shots = screenshotsIn(directory);
                have = number <= int(shots.size());
                if (have) found = shots[size_t(number - 1)];
            }
        }
        if (!have) { out = problem(404, "not_found", boxart ? "There is no cover for this disc on the card" : "The disc has no such screenshot on the card"); return true; }
        const std::string tag = "\"" + id + "-" + (boxart ? std::string("b") : std::to_string(number)) + "-" + std::to_string(found.size) + "-" + std::to_string(found.modified) + "\"";
        out = Response();
        out.headers.push_back({"Cache-Control", "private, no-cache"});   // the address is the same for every disc: ask again, by ETag
        out.headers.push_back({"ETag", tag});
        out.headers.push_back({"X-Content-Type-Options", "nosniff"});
        if (request.ifNoneMatch == tag) { out.status = 304; return true; }
        std::ifstream in(found.path, std::ios::binary);
        std::ostringstream all;
        all << in.rdbuf();
        if (!in) { out = problem(404, "not_found", "The picture could not be read"); return true; }
        out.status = 200;
        out.contentType = "image/jpeg";
        out.body = all.str();
        return true;
    }

    // GET /disc: the GUI's answer, then what the card holds.
    JsonWriter j;
    j.beginObject();
    for (const auto &member : disc.members) {
        if (member.first == "artworkState") continue;
        j.key(member.first);
        writeFlat(j, member.second);
    }
    const std::string searching = textOf(disc, "artworkState");
    if (!directory.empty()) {
        JsonValue metadata, details;
        const bool looked = readJson(directory + "/metadata.json", metadata);
        const std::string year = looked ? textOf(metadata, "release_year") : std::string();
        std::string players, coop, rating, overview;
        if (looked && readJson(directory + "/thegamesdb-details.json", details) && textOf(details, "game_id") == textOf(metadata, "thegamesdb_game_id")) {
            players = textOf(details, "players");
            coop = textOf(details, "coop");
            rating = textOf(details, "rating");
            overview = textOf(details, "overview");
        }
        if (!year.empty()) j.key("year").value(year);
        if (!players.empty()) j.key("players").value(players);
        if (!coop.empty()) j.key("coop").value(coop);
        if (!rating.empty()) j.key("rating").value(rating);
        if (!overview.empty()) j.key("overview").value(overview);
        Picture cover;
        const bool hasCover = pictureAt(directory + "/boxart.jpg", cover);
        const std::vector<Picture> shots = screenshotsIn(directory);
        const std::string base = "/api/v1/disc/artworks/";
        // The id and the file's time in the link: another disc, or a new picture, is another address.
        const auto link = [&](const std::string &name, const Picture &picture) { return base + name + "?disc=" + id + "&v=" + std::to_string(picture.modified); };
        j.key("screenshotCount").value(long(shots.size()));
        j.key("artworks").beginObject().key("boxart");
        if (hasCover) j.value(link("boxart", cover));
        else j.null();
        j.key("screenshots").beginArray();
        for (size_t i = 0; i < shots.size(); ++i) j.value(link("screenshots/" + std::to_string(i + 1), shots[i]));
        j.endArray().endObject();
        const bool any = hasCover || !shots.empty() || !year.empty() || !players.empty() || !overview.empty();
        j.key("artworkState").value(!searching.empty() ? searching : any ? std::string("ready") : looked ? std::string("missing") : std::string("notLookedUp"));
    } else if (!searching.empty()) {
        j.key("artworkState").value(searching);
    }
    j.endObject();
    out.body = j.str();
    return true;
}

}  // namespace api
