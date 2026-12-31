#include "Playlists.h"

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <random>
#include <sys/stat.h>
#include <unistd.h>

#include "Storage.h"

namespace {

std::string lower(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}

size_t utf8Length(const std::string &s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

bool hasControl(const std::string &s) {
    for (unsigned char c : s)
        if (c < 0x20 || c == 0x7f) return true;
    return false;
}

bool validIcon(const std::string &icon) {
    if (icon.empty() || icon.size() > 40) return false;
    for (char c : icon)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    return true;
}

bool isId(const std::string &s) {
    if (s.size() != 8) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

bool exists(const std::string &path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0;
}

// Temp file in the same directory + rename: a power cut leaves the old file.
bool writeAtomic(const std::string &path, const std::string &content) {
    const std::string tmp = path + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(content.data(), 1, content.size(), f) == content.size();
    const bool closed = std::fclose(f) == 0;
    if (!ok || !closed || std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

std::string entryLine(const FavoriteEntry &e) { return e.system + '\t' + e.path + '\t' + e.name + '\n'; }

// A name or path with a tab or a newline would break the line format; the name falls back to the file name.
std::string clean(std::string s) {
    for (char &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

}  // namespace

bool Playlists::isReservedName(const std::string &lowerName) { return lowerName == "favorites" || lowerName == "recently played"; }

bool Playlists::useDatabase() const { return storage::inDatabase(dir_, kDefaultDir); }

bool Playlists::writeToDatabase(db::Database &database, const List &list) {
    db::List out{list.id, "playlist", list.name, list.icon, {}};
    for (const FavoriteEntry &e : list.entries) out.entries.push_back({e.system, e.path, e.name});
    return db::writeList(database, out);
}

bool Playlists::storeIn(db::Database &database) const {
    for (const List &list : lists_)
        if (!writeToDatabase(database, list)) return false;
    return true;
}

void Playlists::load() {
    lists_.clear();
    ++generation_;
    if (useDatabase()) {
        db::Database *d = storage::database();
        if (!d) return;
        for (const db::List &stored : db::lists(*d, "playlist")) {
            List list;
            list.id = stored.id;
            list.name = stored.name;
            list.icon = stored.icon;
            for (const db::Entry &e : stored.entries)
                if (list.paths.insert(e.path).second) list.entries.push_back({e.system, e.path, e.name});
            lists_.push_back(std::move(list));
        }
        sortLists();
        return;
    }
    DIR *dir = ::opendir(dir_.c_str());
    if (!dir) return;
    std::vector<std::string> ids;
    while (const dirent *e = ::readdir(dir)) {
        const std::string name = e->d_name;
        const std::string suffix = ".title.txt";
        if (name.size() == 8 + suffix.size() && name.compare(8, suffix.size(), suffix) == 0 && isId(name.substr(0, 8))) ids.push_back(name.substr(0, 8));
    }
    ::closedir(dir);
    for (const std::string &id : ids) {
        List list;
        list.id = id;
        std::ifstream title(titlePath(id));
        std::getline(title, list.name);
        std::getline(title, list.icon);
        while (!list.name.empty() && list.name.back() == '\r') list.name.pop_back();
        while (!list.icon.empty() && list.icon.back() == '\r') list.icon.pop_back();
        list.name = trim(list.name);
        if (list.name.empty()) continue;          // a title without a name is not a playlist
        if (!validIcon(list.icon)) list.icon = kDefaultIcon;
        std::ifstream games(gamesPath(id));
        std::string line;
        while (std::getline(games, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t first = line.find('\t');
            if (first == std::string::npos) continue;
            const size_t second = line.find('\t', first + 1);
            FavoriteEntry entry;
            entry.system = line.substr(0, first);
            entry.path = second == std::string::npos ? line.substr(first + 1) : line.substr(first + 1, second - first - 1);
            if (entry.path.empty() || !list.paths.insert(entry.path).second) continue;   // damaged or duplicate
            if (second != std::string::npos) entry.name = line.substr(second + 1);
            if (entry.name.empty()) {
                const size_t slash = entry.path.find_last_of('/');
                entry.name = slash == std::string::npos ? entry.path : entry.path.substr(slash + 1);
            }
            list.entries.push_back(std::move(entry));
        }
        lists_.push_back(std::move(list));
    }
    sortLists();
}

void Playlists::sortLists() {
    std::sort(lists_.begin(), lists_.end(), [](const List &a, const List &b) {
        const std::string x = lower(a.name), y = lower(b.name);
        return x != y ? x < y : a.id < b.id;
    });
}

const Playlists::List *Playlists::find(const std::string &id) const {
    for (const List &l : lists_)
        if (l.id == id) return &l;
    return nullptr;
}

Playlists::List *Playlists::findMutable(const std::string &id) {
    for (List &l : lists_)
        if (l.id == id) return &l;
    return nullptr;
}

bool Playlists::contains(const std::string &id, const std::string &path) const {
    const List *l = find(id);
    return l && l->paths.count(path) != 0;
}

std::vector<std::string> Playlists::listsContaining(const std::string &path) const {
    std::vector<std::string> out;
    for (const List &l : lists_)
        if (l.paths.count(path)) out.push_back(l.id);
    return out;
}

Playlists::Result Playlists::checkName(const std::string &name, std::string &cleanName, const std::string &ignoreId) const {
    cleanName = trim(name);
    if (cleanName.empty()) return Result::Empty;
    if (hasControl(cleanName)) return Result::Empty;
    if (utf8Length(cleanName) > kMaxNameChars) return Result::TooLong;
    const std::string key = lower(cleanName);
    if (isReservedName(key)) return Result::Reserved;
    for (const List &l : lists_)
        if (l.id != ignoreId && lower(l.name) == key) return Result::Exists;
    return Result::Ok;
}

bool Playlists::writeTitle(const List &list) const {
    if (useDatabase()) {
        db::Database *d = storage::database();
        return d && writeToDatabase(*d, list);
    }
    return writeAtomic(titlePath(list.id), list.name + "\n" + list.icon + "\n");
}

bool Playlists::writeGames(const List &list) const {
    if (useDatabase()) {
        db::Database *d = storage::database();
        return d && writeToDatabase(*d, list);
    }
    std::string content;
    for (const FavoriteEntry &e : list.entries) content += entryLine(e);
    return writeAtomic(gamesPath(list.id), content);
}

Playlists::Result Playlists::create(const std::string &name, const std::string &icon, std::string &idOut) {
    std::string cleanName;
    const Result r = checkName(name, cleanName);
    if (r != Result::Ok) return r;
    const std::string useIcon = icon.empty() ? std::string(kDefaultIcon) : icon;
    if (!validIcon(useIcon)) return Result::BadIcon;

    // The root exists on the device; only the playlists directory is made here.
    if (!useDatabase() && ::mkdir(dir_.c_str(), 0755) != 0 && !exists(dir_)) return Result::WriteFailed;

    static std::mt19937 random{std::random_device{}()};
    std::string id;
    for (int attempt = 0; attempt < 32; ++attempt) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%08x", unsigned(random()));
        if (!find(buf) && !exists(titlePath(buf)) && !exists(gamesPath(buf))) { id = buf; break; }
    }
    if (id.empty()) return Result::WriteFailed;

    List list;
    list.id = id;
    list.name = cleanName;
    list.icon = useIcon;
    // Games file first, the title last: the title makes the playlist exist.
    if (!writeGames(list) || !writeTitle(list)) {
        std::remove(gamesPath(id).c_str());
        std::remove(titlePath(id).c_str());
        return Result::WriteFailed;
    }
    lists_.push_back(std::move(list));
    sortLists();
    ++generation_;
    idOut = id;
    return Result::Ok;
}

Playlists::Result Playlists::rename(const std::string &id, const std::string &name) {
    List *l = findMutable(id);
    if (!l) return Result::NotFound;
    std::string cleanName;
    const Result r = checkName(name, cleanName, id);
    if (r != Result::Ok) return r;
    if (cleanName == l->name) return Result::Ok;
    const std::string old = l->name;
    l->name = cleanName;
    if (!writeTitle(*l)) { l->name = old; return Result::WriteFailed; }
    sortLists();
    ++generation_;
    return Result::Ok;
}

Playlists::Result Playlists::setIcon(const std::string &id, const std::string &icon) {
    List *l = findMutable(id);
    if (!l) return Result::NotFound;
    if (!validIcon(icon)) return Result::BadIcon;
    if (icon == l->icon) return Result::Ok;
    const std::string old = l->icon;
    l->icon = icon;
    if (!writeTitle(*l)) { l->icon = old; return Result::WriteFailed; }
    ++generation_;
    return Result::Ok;
}

Playlists::Result Playlists::remove(const std::string &id) {
    List *l = findMutable(id);
    if (!l) return Result::NotFound;
    // The title first: without it the playlist is gone even if the second removal fails (the games file is then an orphan).
    if (useDatabase()) {
        db::Database *d = storage::database();
        if (!d || !db::removeList(*d, id)) return Result::WriteFailed;
    } else {
        if (std::remove(titlePath(id).c_str()) != 0 && exists(titlePath(id))) return Result::WriteFailed;
        std::remove(gamesPath(id).c_str());
    }
    lists_.erase(lists_.begin() + (l - lists_.data()));
    ++generation_;
    return Result::Ok;
}

Playlists::Result Playlists::add(const std::string &id, const std::string &system, const std::string &path, const std::string &name) {
    List *l = findMutable(id);
    if (!l) return Result::NotFound;
    if (path.empty()) return Result::Empty;
    if (l->paths.count(path)) return Result::Duplicate;
    FavoriteEntry entry{clean(system), clean(path), clean(name)};
    if (entry.name.empty()) entry.name = entry.path.substr(entry.path.find_last_of('/') == std::string::npos ? 0 : entry.path.find_last_of('/') + 1);
    if (useDatabase()) {
        List next = *l;
        next.entries.push_back(entry);
        if (!writeGames(next)) return Result::WriteFailed;
        l->paths.insert(entry.path);
        l->entries.push_back(std::move(entry));
        ++generation_;
        return Result::Ok;
    }
    // Append one line; no rewrite. A failed append leaves the file as it was (a partial line is skipped when read).
    FILE *f = std::fopen(gamesPath(id).c_str(), "ab");
    if (!f) return Result::WriteFailed;
    const std::string line = entryLine(entry);
    const bool ok = std::fwrite(line.data(), 1, line.size(), f) == line.size();
    const bool closed = std::fclose(f) == 0;
    if (!ok || !closed) return Result::WriteFailed;
    l->paths.insert(entry.path);
    l->entries.push_back(std::move(entry));
    ++generation_;
    return Result::Ok;
}

Playlists::Result Playlists::removePaths(const std::string &id, const std::vector<std::string> &paths) {
    List *l = findMutable(id);
    if (!l) return Result::NotFound;
    std::unordered_set<std::string> drop(paths.begin(), paths.end());
    bool any = false;
    for (const std::string &p : drop)
        if (l->paths.count(p)) { any = true; break; }
    if (!any) return Result::Ok;
    std::vector<FavoriteEntry> kept;
    kept.reserve(l->entries.size());
    for (const FavoriteEntry &e : l->entries)
        if (!drop.count(e.path)) kept.push_back(e);
    List next = *l;
    next.entries = std::move(kept);
    if (!writeGames(next)) return Result::WriteFailed;
    l->entries = std::move(next.entries);
    l->paths.clear();
    for (const FavoriteEntry &e : l->entries) l->paths.insert(e.path);
    ++generation_;
    return Result::Ok;
}
