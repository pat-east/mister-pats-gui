#include "RommIndex.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include "GameInfoStore.h"
#include "MiniJson.h"
#include "SafeFileWrite.h"
#include "ScreenScraperNames.h"

namespace {

constexpr const char *kHeader = "#mister-pat romm 1";

std::string escape(const std::string &text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') continue;
        else out += c;
    }
    return out;
}

std::string unescape(const std::string &text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            const char n = text[++i];
            out += n == 'n' ? '\n' : n == 't' ? '\t' : n;
        } else out += text[i];
    }
    return out;
}

std::string keep(const std::string &text, size_t limit) { return text.size() <= limit ? text : text.substr(0, limit); }

// The first `max` distinct non-empty strings of a JSON list, joined with ", ".
std::string joined(const JsonValue &list, size_t max, size_t each) {
    std::vector<std::string> seen;
    for (const JsonValue &item : list.items) {
        // RomM sends plain strings; an object with a name is accepted too (older answers).
        std::string text = item.isString() ? item.text : item["name"].asString();
        if (text.empty()) continue;
        text = keep(text, each);
        bool dup = false;
        for (const std::string &s : seen) dup = dup || s == text;
        if (!dup) seen.push_back(text);
        if (seen.size() >= max) break;
    }
    std::string out;
    for (size_t i = 0; i < seen.size(); ++i) out += (i ? ", " : "") + seen[i];
    return out;
}

std::string lastPart(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

}  // namespace

std::string RommIndex::cacheFile(const std::string &directory, const std::string &systemKey) {
    return directory + "/" + ScreenScraperNames::fileSafe(systemKey) + ".tsv";
}

std::string RommIndex::nameKey(const std::string &fileName) {
    std::string out = fileName;
    for (char &c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string RommIndex::stemKey(const std::string &fileName) {
    std::string out = nameKey(fileName);
    const size_t dot = out.find_last_of('.');
    // An extension is a short tail of letters and digits; "Dr. Mario" has a dot that is not one.
    if (dot != std::string::npos && dot > 0 && out.size() - dot >= 2 && out.size() - dot <= 5) {
        bool ext = true;
        for (size_t i = dot + 1; i < out.size(); ++i) ext = ext && std::isalnum(static_cast<unsigned char>(out[i]));
        if (ext) out.resize(dot);
    }
    return out;
}

bool RommIndex::fromJson(const JsonValue &rom, Entry &out) {
    out = Entry();
    out.fileName = rom["fs_name"].asString();
    if (out.fileName.empty() || out.fileName.find_first_of("\t\n\r/") != std::string::npos) return false;
    out.id = rom["id"].asInteger();
    out.cover = rom["path_cover_large"].asString();
    if (out.cover.empty()) {
        const std::string remote = rom["url_cover"].asString();
        if (remote.compare(0, 8, "https://") == 0) out.cover = remote;
    }
    if (out.cover.find_first_of("\t\n\r") != std::string::npos) out.cover.clear();
    out.overview = GameInfoStore::clipOverview(GameInfoStore::plainText(rom["summary"].asString()));

    const JsonValue &m = rom["metadatum"];
    out.meta.genre = joined(m["genres"], 2, 60);
    out.meta.developer = joined(m["developers"], 1, 120);
    out.meta.publisher = joined(m["publishers"], 1, 120);
    if (out.meta.developer.empty()) out.meta.developer = joined(m["companies"], 1, 120);
    out.meta.players = keep(m["player_count"].asString(), 20);

    // first_release_date: milliseconds since 1970 (older servers sent seconds).
    long long when = m["first_release_date"].asInteger();
    if (when > 100000000000LL) when /= 1000;
    if (when > 0) {
        const time_t t = static_cast<time_t>(when);
        struct tm parts {};
        if (gmtime_r(&t, &parts)) {
            const int year = parts.tm_year + 1900;
            if (year >= 1950 && year <= 2100) out.meta.year = std::to_string(year);
        }
    }
    // average_rating: the providers' ratings averaged, 0 to 100. The library shows stars from 0 to 5.
    const JsonValue &rating = m["average_rating"];
    if (rating.isNumber() && rating.number > 0.0 && rating.number <= 100.0) {
        char text[16];
        std::snprintf(text, sizeof(text), "%.1f", rating.number / 20.0);
        out.meta.rating = text;
    }
    return true;
}

bool RommIndex::write(const std::string &file, const std::vector<Entry> &entries) {
    std::ostringstream out;
    out << kHeader << '\n';
    for (const Entry &e : entries) {
        out << escape(e.fileName) << '\t' << e.id << '\t' << escape(e.cover) << '\t' << escape(e.overview) << '\t'
            << escape(e.meta.developer) << '\t' << escape(e.meta.publisher) << '\t' << escape(e.meta.genre) << '\t'
            << escape(e.meta.year) << '\t' << escape(e.meta.players) << '\t' << escape(e.meta.rating) << '\n';
    }
    return SafeFileWrite::atomicWrite(file, out.str());
}

bool RommIndex::load(const std::string &file) {
    entries_.clear();
    byName_.clear();
    byStem_.clear();
    std::ifstream in(file);
    std::string line;
    if (!std::getline(in, line) || line != kHeader) return false;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        size_t from = 0;
        for (;;) {
            const size_t tab = line.find('\t', from);
            f.push_back(unescape(line.substr(from, tab == std::string::npos ? std::string::npos : tab - from)));
            if (tab == std::string::npos) break;
            from = tab + 1;
        }
        if (f.size() < 10 || f[0].empty()) continue;
        Entry e;
        e.fileName = f[0];
        e.id = std::strtoll(f[1].c_str(), nullptr, 10);
        e.cover = f[2];
        e.overview = f[3];
        e.meta.developer = f[4];
        e.meta.publisher = f[5];
        e.meta.genre = f[6];
        e.meta.year = f[7];
        e.meta.players = f[8];
        e.meta.rating = f[9];
        const size_t index = entries_.size();
        entries_.push_back(std::move(e));
        byName_.emplace(nameKey(entries_.back().fileName), index);   // the first one wins: two files of the same name are one game
        byStem_.emplace(stemKey(entries_.back().fileName), index);
    }
    return !entries_.empty();
}

const RommIndex::Entry *RommIndex::find(const std::string &gamePath) const {
    if (entries_.empty()) return nullptr;
    std::vector<std::string> names{lastPart(gamePath)};
    const size_t zip = nameKey(gamePath).find(".zip/");
    if (zip != std::string::npos) names.push_back(lastPart(gamePath.substr(0, zip + 4)));
    for (const std::string &name : names) {
        const auto exact = byName_.find(nameKey(name));
        if (exact != byName_.end()) return &entries_[exact->second];
    }
    for (const std::string &name : names) {
        const auto stem = byStem_.find(stemKey(name));
        if (stem != byStem_.end()) return &entries_[stem->second];
    }
    return nullptr;
}

std::vector<std::string> RommIndex::mountedFolders(const std::string &mglText) {
    std::vector<std::string> folders;
    const std::string low = nameKey(mglText);
    for (size_t at = low.find("path="); at != std::string::npos; at = low.find("path=", at + 5)) {
        const size_t open = at + 5;
        if (open >= low.size() || (low[open] != '"' && low[open] != '\'')) continue;
        const size_t close = mglText.find(mglText[open], open + 1);
        if (close == std::string::npos) break;
        std::string path = mglText.substr(open + 1, close - open - 1);
        static const char *const kEntities[][2] = {{"&apos;", "'"}, {"&quot;", "\""}, {"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"}};
        for (const auto &entity : kEntities) {
            const std::string from = entity[0];
            for (size_t p = path.find(from); p != std::string::npos; p = path.find(from, p + 1)) path.replace(p, from.size(), entity[1]);
        }
        // The last "media" folder of the path: a full path starts with one too ("/media/fat/games/AO486/media/dune 2/...").
        const std::string key = "/" + nameKey(path);
        const size_t media = key.rfind("/media/");
        if (media == std::string::npos) continue;
        const size_t from = media + 6;   // in `path`, which lacks the added slash
        const size_t end = path.find('/', from);
        if (end == std::string::npos || end == from) continue;   // a file in media itself
        const std::string folder = path.substr(from, end - from);
        if (std::find(folders.begin(), folders.end(), folder) == folders.end()) folders.push_back(folder);
    }
    return folders;
}

void RommGameList::add(size_t system, const std::string &path) {
    auto note = [system](std::unordered_map<std::string, std::vector<size_t>> &map, const std::string &key) {
        std::vector<size_t> &list = map[key];
        if (std::find(list.begin(), list.end(), system) == list.end()) list.push_back(system);
    };
    std::vector<std::string> names{lastPart(path)};
    const std::string key = RommIndex::nameKey(path);
    const size_t zip = key.find(".zip/");
    if (zip != std::string::npos) names.push_back(lastPart(path.substr(0, zip + 4)));
    for (const std::string &name : names) {
        note(byName_, RommIndex::nameKey(name));
        note(byStem_, RommIndex::stemKey(name));
    }
    if (key.size() <= 4 || key.compare(key.size() - 4, 4, ".mgl") != 0) return;
    std::ifstream in(path, std::ios::binary);
    std::string text(16384, '\0');
    in.read(&text[0], std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    for (const std::string &folder : RommIndex::mountedFolders(text)) {
        auto &list = byFolder_[RommIndex::nameKey(folder)];
        const std::pair<size_t, std::string> game{system, names.front()};
        if (std::find(list.begin(), list.end(), game) == list.end()) list.push_back(game);
    }
}

std::vector<RommGameList::Match> RommGameList::match(const RommIndex::Entry &rom) const {
    std::vector<Match> out;
    auto of = [&out](size_t system) -> Match & {
        for (Match &m : out) if (m.system == system) return m;
        out.push_back(Match());
        out.back().system = system;
        return out.back();
    };
    const auto folder = byFolder_.find(RommIndex::nameKey(rom.fileName));
    if (folder != byFolder_.end()) {
        for (const auto &game : folder->second) {
            RommIndex::Entry e = rom;
            e.fileName = game.second;
            of(game.first).entries.push_back(std::move(e));
        }
    }
    auto named = byName_.find(RommIndex::nameKey(rom.fileName));
    if (named == byName_.end()) {
        named = byStem_.find(RommIndex::stemKey(rom.fileName));
        if (named == byStem_.end()) return out;
    }
    for (size_t system : named->second) of(system).entries.push_back(rom);
    return out;
}
