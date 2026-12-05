#include "ExtraCoreCatalog.h"

#include <set>

#include "Downloader.h"
#include "ExtraCoreData.h"
#include "MiniJson.h"

namespace extracores {
namespace {

constexpr uint64_t kMaxFileSize = 64ull * 1024 * 1024;

// Where an extra core may write. Widened on purpose, one reviewed entry at a time, never by the catalog's own data.
// Only the own top-level folder "_Extra": its cores/ folder is separate from the official _Arcade/cores (see _vnext/EXTRA-CORES.md,
// "Isolation from the official cores"). Nothing here may ever write into _Arcade.
const char *const kAllowedRoots[] = {"_Extra/"};

bool safeName(const std::string &s, size_t maxLen) {
    if (s.empty() || s.size() > maxLen) return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return false;
    return s[0] != '.';
}

bool hex64(const std::string &s) {
    if (s.size() != 64) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

// Plain file-name characters only: letters, digits, space, and - _ . ( ) , & '
bool plainPathChars(const std::string &s) {
    for (unsigned char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' ||
                        c == '-' || c == '_' || c == '.' || c == '(' || c == ')' || c == ',' || c == '/' || c == '+';
        if (!ok) return false;
    }
    return true;
}

std::string str(const JsonValue &v) { return v.isString() ? v.text : std::string(); }

bool fail(std::string &error, const std::string &id, const std::string &why) {
    error = (id.empty() ? std::string("catalog") : "entry " + id) + ": " + why;
    return false;
}

bool parseEntry(const JsonValue &e, Entry &out, std::string &error) {
    out.id = str(e["id"]);
    if (!safeName(out.id, 48)) return fail(error, out.id, "bad id");
    out.title = str(e["title"]);
    out.summary = str(e["summary"]);
    out.year = str(e["year"]);
    out.maker = str(e["maker"]);
    out.license = str(e["license"]);
    out.source = str(e["source"]);
    out.version = str(e["version"]);
    out.tested = str(e["tested"]);
    out.requirement = str(e["requirement"]);
    if (out.title.empty() || out.summary.empty()) return fail(error, out.id, "title and summary are required");
    if (!safeName(out.version, 24)) return fail(error, out.id, "bad version");
    if (out.source.compare(0, 8, "https://") != 0) return fail(error, out.id, "source must be an https URL");

    const JsonValue &files = e["files"];
    if (!files.isArray() || files.items.empty()) return fail(error, out.id, "no files");
    std::set<std::string> dests;
    for (const JsonValue &f : files.items) {
        File file;
        file.url = str(f["url"]);
        file.sha256 = str(f["sha256"]);
        file.size = static_cast<uint64_t>(f["size"].asInteger(0));
        file.dest = str(f["dest"]);
        if (!Downloader::safeUrl(file.url) || file.url.compare(0, 8, "https://") != 0)
            return fail(error, out.id, "unsafe or non-https URL: " + file.url);
        if (!hex64(file.sha256)) return fail(error, out.id, "bad SHA-256 for " + file.dest);
        if (file.size == 0 || file.size > kMaxFileSize) return fail(error, out.id, "bad size for " + file.dest);
        if (!validDestination(file.dest)) return fail(error, out.id, "bad destination: " + file.dest);
        if (!dests.insert(file.dest).second) return fail(error, out.id, "duplicate destination: " + file.dest);
        out.files.push_back(file);
    }

    const JsonValue &games = e["games"];
    if (games.isArray()) {
        for (const JsonValue &g : games.items) {
            Game game;
            game.id = str(g["id"]);
            game.title = str(g["title"]);
            game.mra = str(g["mra"]);
            game.romZip = str(g["romZip"]);
            game.romFolder = str(g["romFolder"]);
            game.diskImage = str(g["diskImage"]);
            game.diskFolder = str(g["diskFolder"]);
            game.diskHint = str(g["diskHint"]);
            if (!safeName(game.id, 32) || game.title.empty()) return fail(error, out.id, "bad game");
            if (!dests.count(game.mra)) return fail(error, out.id, "game " + game.id + ": its MRA is not one of the files");
            out.games.push_back(game);
        }
    }

    const JsonValue &notes = e["notes"];
    if (notes.isArray())
        for (const JsonValue &n : notes.items)
            if (n.isString() && !n.text.empty()) out.notes.push_back(n.text);
    return true;
}

}  // namespace

bool validDestination(const std::string &dest) {
    if (dest.empty() || dest.size() > 200 || dest[0] == '/' || dest.back() == '/') return false;
    if (!plainPathChars(dest)) return false;
    // no empty, "." or ".." parts
    size_t start = 0;
    while (start <= dest.size()) {
        size_t slash = dest.find('/', start);
        if (slash == std::string::npos) slash = dest.size();
        const std::string part = dest.substr(start, slash - start);
        if (part.empty() || part == "." || part == "..") return false;
        start = slash + 1;
    }
    for (const char *root : kAllowedRoots)
        if (dest.compare(0, std::string(root).size(), root) == 0) return true;
    return false;
}

bool parseCatalog(const std::string &json, std::vector<Entry> &out, std::string &error) {
    out.clear();
    JsonValue root;
    if (!parseJson(json, root, error)) return false;
    const JsonValue &entries = root["entries"];
    if (!entries.isArray()) { error = "catalog: no entries"; return false; }
    std::set<std::string> ids;
    for (const JsonValue &e : entries.items) {
        Entry entry;
        if (!parseEntry(e, entry, error)) { out.clear(); return false; }
        if (!ids.insert(entry.id).second) { out.clear(); return fail(error, entry.id, "duplicate id"); }
        out.push_back(std::move(entry));
    }
    // a destination shared by two entries must be the same file
    for (size_t i = 0; i < out.size(); ++i)
        for (size_t j = i + 1; j < out.size(); ++j)
            for (const File &a : out[i].files)
                for (const File &b : out[j].files)
                    if (a.dest == b.dest && (a.sha256 != b.sha256 || a.size != b.size || a.url != b.url)) {
                        const std::string dest = a.dest;
                        out.clear();
                        return fail(error, std::string(), "entries disagree about the shared file " + dest);
                    }
    return true;
}

const std::vector<Entry> &builtInCatalog() {
    static const std::vector<Entry> catalog = [] {
        std::vector<Entry> entries;
        std::string error;
        // The data is part of the source and covered by a test; a broken catalog yields an empty list, never a half-trusted one.
        if (!parseCatalog(kBuiltInCatalogJson, entries, error)) entries.clear();
        return entries;
    }();
    return catalog;
}

}  // namespace extracores
