#include <algorithm>
#include <cctype>

#include "api/ApiCore.h"
#include "api/IconSource.h"
#include "api/JsonWriter.h"

// GET /icons and GET /icons/{name}: the icons a playlist can have, as a list of names and as SVG (docs/openapi.yaml, tag Playlists).

namespace api {
namespace {

std::string replaceAll(std::string text, const std::string &from, const std::string &to) {
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
    return text;
}

const std::string *param(const Request &r, const char *name) {
    const auto it = r.query.find(name);
    return it == r.query.end() ? nullptr : &it->second;
}

}  // namespace

bool Api::playlistIconKnown(const std::string &icon) const {
    if (!icons_) return true;
    const std::vector<std::string> all = icons_->playlistIcons();
    return std::find(all.begin(), all.end(), icon) != all.end();
}

bool Api::iconsRoute(const Request &request, Response &out) {
    const std::string prefix = "/api/v1/icons";
    if (request.path != prefix && request.path.compare(0, prefix.size() + 1, prefix + "/") != 0) return false;
    if (!icons_) { out = problem(404, "not_found", "There is nothing here"); return true; }
    if (request.method != "GET") {
        out = problem(405, "invalid_request", "This address only answers GET");
        out.headers.push_back({"Allow", "GET"});
        return true;
    }
    out.headers.push_back({"Cache-Control", "no-store"});
    if (request.path == prefix) {
        std::string set = "playlist";
        if (const std::string *s = param(request, "set")) set = *s;
        if (set != "playlist" && set != "all") { out = problem(400, "invalid_request", "The request is not valid", "set must be playlist or all."); return true; }
        std::string q;
        if (const std::string *s = param(request, "q")) for (char c : *s) q += char(std::tolower(static_cast<unsigned char>(c)));
        const std::vector<std::string> curated = icons_->playlistIcons();
        const std::vector<std::string> names = set == "all" ? icons_->allIcons() : curated;
        JsonWriter j;
        j.beginObject().key("items").beginArray();
        long total = 0;
        for (const std::string &n : names) {
            if (!q.empty() && n.find(q) == std::string::npos) continue;
            ++total;
            j.beginObject().key("name").value(n).key("playlist").value(std::find(curated.begin(), curated.end(), n) != curated.end()).endObject();
        }
        j.endArray().key("total").value(total).endObject();
        Response r;
        r.body = j.str();
        r.headers = out.headers;
        out = r;
        return true;
    }
    const std::string name = request.path.substr(prefix.size() + 1);
    if (name.empty() || name.size() > 60 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) { out = problem(404, "not_found", "There is no such icon"); return true; }
    std::string svg;
    if (!icons_->svg(name, svg)) { out = problem(404, "not_found", "There is no such icon"); return true; }
    if (const std::string *c = param(request, "color")) {
        if (c->empty() || c->size() > 8 || c->find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) { out = problem(400, "invalid_request", "The request is not valid", "color is a hex value without #, for example ffcc00."); return true; }
        svg = replaceAll(svg, "currentColor", "#" + *c);
    }
    if (const std::string *s = param(request, "size")) {
        const long size = std::atol(s->c_str());
        if (size < 16 || size > 512 || s->find_first_not_of("0123456789") != std::string::npos) { out = problem(400, "invalid_request", "The request is not valid", "size is a number from 16 to 512."); return true; }
        svg = replaceAll(replaceAll(svg, "width=\"16\"", "width=\"" + std::to_string(size) + "\""), "height=\"16\"", "height=\"" + std::to_string(size) + "\"");
    }
    Response r;
    r.contentType = "image/svg+xml";
    r.body = svg;
    r.headers = out.headers;
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
    out = r;
    return true;
}

}  // namespace api
