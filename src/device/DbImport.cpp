#include "DbImport.h"
#include "db/Cache.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <set>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

#include "BaseGameLibrary.h"
#include "GameFolders.h"
#include "RomId.h"
#include "SystemCatalog.h"
#include "DebugLog.h"
#include "Favorites.h"
#include "Fingerprint.h"
#include "GameDatabase.h"
#include "GameNames.h"
#include "History.h"
#include "Playlists.h"
#include "SettingsText.h"
#include "Storage.h"
#include "Version.h"
#include "VersionChoice.h"

std::string gameScreenshotKey(const std::string &system, const std::string &title);   // GameNames.cpp

namespace dbimport {
namespace {

constexpr const char *kDone = "import.flatfiles";

std::vector<std::string> tabs(const std::string &line) {
    std::vector<std::string> out;
    size_t at = 0;
    for (size_t tab = line.find('\t'); tab != std::string::npos; tab = line.find('\t', at)) {
        out.push_back(line.substr(at, tab - at));
        at = tab + 1;
    }
    out.push_back(line.substr(at));
    return out;
}

std::vector<std::vector<std::string>> rowsOf(const std::string &file, size_t fields) {
    std::vector<std::vector<std::string>> out;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> row = tabs(line);
        if (row.size() >= fields) out.push_back(std::move(row));
    }
    return out;
}

const char *const kCatalogues[] = {GameDatabase::kArcadeManufacturers, GameDatabase::kArcadeCategories};

// The system's folders as the game list sees them: its own, the same system's in the other drives when folders are merged, and every
// root its files are in.
GameSystem shownSystem(const db::System &system, const std::vector<db::Root> &roots, const std::vector<db::FileRow> &rows) {
    GameSystem shown;
    shown.name = system.name;
    shown.dbKey = system.key;
    shown.discBased = system.discBased;
    shown.isArcade = system.key == "Arcade";
    std::set<std::string> seen;
    auto add = [&](const std::string &dir) { if (seen.insert(dir).second) shown.romDirs.push_back(dir); };
    if (system.rootId >= 0 && size_t(system.rootId) < roots.size() && !system.dir.empty()) {
        const std::string primary = roots[system.rootId].path + "/" + system.dir;
        add(primary);
        for (const std::string &dir : gamefolders::otherSystemDirs(primary, GameDatabase::mountPoints(), &SystemCatalog::keyFor)) add(dir);
    }
    for (const db::FileRow &row : rows)
        if (row.rootId >= 0 && size_t(row.rootId) < roots.size() && !system.dir.empty()) add(roots[row.rootId].path + "/" + system.dir);
    return shown;
}

// What makes the files of a system games: the game list's own rule (GameGrouping.cpp), so the database and the screen say the same.
// Each file gets its game's name and group, and what its own name says (region, release, revision).
void identify(std::vector<db::FileRow> &rows, const db::System &system, const std::vector<db::Root> &roots) {
    const GameSystem shown = shownSystem(system, roots, rows);
    std::vector<Game> games;
    std::map<std::string, std::vector<size_t>> at;   // full path -> its rows
    std::map<std::string, std::string> first;        // ROM id -> the first file that has it
    std::vector<std::pair<size_t, std::string>> copies;   // a later row with the same ROM, and that file
    for (size_t i = 0; i < rows.size(); ++i) {
        db::FileRow &file = rows[i];
        const std::string root = file.rootId >= 0 && size_t(file.rootId) < roots.size() ? roots[file.rootId].path : std::string();
        const std::string full = root + "/" + file.path;
        const std::string name = gamenames::nameFor(full, system.discBased, shown.romDirs);
        std::vector<std::string> labels;
        std::string title = gamenames::versionTitle(name, &labels);
        if (title.empty()) title = name;
        file.title = title;
        file.titleKey = gamenames::versionKey(title);
        file.group = full;
        file.region = gamenames::regionsOf(labels);
        file.release = gamenames::releaseOf(labels);
        file.revision = gamenames::revisionOf(labels);
        file.mediaKey = gameScreenshotKey(system.key, title);
        at[full].push_back(i);
        if (SystemCatalog::isSystemFile(system.key, full)) continue;   // not in the game list
        if (romid::interchangeable(file.romId, full)) {
            const auto same = first.emplace(file.romId, full);
            if (!same.second) { copies.push_back({i, same.first->second}); continue; }
        }
        Game game;
        game.path = full;
        game.name = name;
        games.push_back(std::move(game));
    }
    for (const Game &game : BaseGameLibrary::organizeGames(shown, std::move(games))) {
        std::vector<std::string> members;
        for (const Game::Variant &version : game.versions) members.push_back(version.path);
        if (members.empty()) members.push_back(game.path);
        for (const std::string &member : members)
            for (size_t i : at[member]) {
                db::FileRow &file = rows[i];
                file.group = members.front();
                file.title = game.name;
                file.titleKey = gamenames::versionKey(game.name);
                file.mediaKey = gameScreenshotKey(system.key, game.name);
            }
    }
    for (const auto &copy : copies) {
        const db::FileRow &original = rows[at[copy.second].front()];
        db::FileRow &file = rows[copy.first];
        file.group = original.group;
        file.title = original.title;
        file.titleKey = original.titleKey;
        file.mediaKey = original.mediaKey;
    }
}

// `ids`: reads what each file is (RomId.h); `read` is told of every file.
bool readList(const std::string &directory, const std::string &key, db::GameList &list, const db::System *system = nullptr,
              romid::Cache *ids = nullptr, const std::function<void()> &read = std::function<void()>(),
              const std::map<std::string, std::string> *known = nullptr) {
    std::vector<db::FileRow> &rows = list.lists[key];
    for (const auto &row : rowsOf(directory + "/" + key + ".tsv", 2)) {
        db::FileRow file;
        file.rootId = std::atoi(row[0].c_str());
        file.path = row[1];
        rows.push_back(file);
    }
    if (system && ids) {
        const std::vector<std::string> extensions = SystemCatalog::extensionsFor(system->key);
        for (db::FileRow &file : rows) {
            if (file.rootId >= 0 && size_t(file.rootId) < list.roots.size()) {
                const std::string full = list.roots[file.rootId].path + "/" + file.path;
                const auto have = known ? known->find(full) : std::map<std::string, std::string>::const_iterator();
                file.romId = known && have != known->end() ? have->second : ids->of(full, extensions);
            }
            if (read) read();
        }
    }
    if (system) identify(rows, *system, list.roots);
    return true;
}

constexpr const char *kSettingsDone = "import.settings";

// The cache takes a file of the same size and time for the one it read before, and another file can have both. When a new place
// holds the ROM of a known file, that file is read again: it may be another one by now (Issue #12). `handed`: the ids the caller
// has already; a doubted file is taken out of them, so that it is really read.
void doubtCopies(db::Database &database, const std::string &directory, const db::GameList &list, romid::Cache &ids,
                 std::map<std::string, std::string> &handed) {
    std::map<std::string, std::string> known;   // path -> ROM id
    for (const db::Identity &identity : db::identities(database))
        if (!identity.romId.empty()) known[identity.path] = identity.romId;
    if (known.empty()) return;   // the first import: everything is read anyway
    std::set<std::string> arrived;   // the ROM ids at places that are new
    for (const auto &system : rowsOf(directory + "/catalog.tsv", 8)) {
        const std::vector<std::string> extensions = SystemCatalog::extensionsFor(system[0]);
        for (const auto &row : rowsOf(directory + "/" + system[0] + ".tsv", 2)) {
            const size_t root = size_t(std::atoi(row[0].c_str()));
            if (root >= list.roots.size()) continue;
            const std::string path = list.roots[root].path + "/" + row[1];
            if (known.count(path)) continue;
            const auto have = handed.find(path);
            const std::string id = have != handed.end() ? have->second : ids.of(path, extensions);
            if (!id.empty()) arrived.insert(id);
        }
    }
    for (const auto &entry : known)
        if (arrived.count(entry.second)) {
            ids.forget(entry.first);
            handed.erase(entry.first);
        }
}

// A drive under /media/usb or /media/fat/cifs is there when something is mounted on it; any other root when the folder is.
bool isMounted(const std::string &root) {
    struct stat st;
    if (stat(root.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    if (root.compare(0, 10, "/media/usb") != 0) return true;
    std::ifstream mounts("/proc/mounts");
    std::string device, point, rest;
    while (mounts >> device >> point && std::getline(mounts, rest))
        if (root == point || (root.size() > point.size() && root.compare(0, point.size(), point) == 0 && root[point.size()] == '/' && point.compare(0, 10, "/media/usb") == 0))
            return true;
    return false;
}

std::vector<std::string> linesOf(const std::string &file, bool &exists) {
    std::vector<std::string> out;
    std::ifstream in(file);
    exists = bool(in);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(line);
    }
    return out;
}

// One settings file into its options. A file that is not there gives no options: the defaults.
bool importSettingsFile(db::Database &database, const std::string &directory, const std::string &name) {
    bool exists = false;
    const std::vector<std::string> lines = linesOf(directory + "/" + name, exists);
    if (!exists) return true;
    if (name == "preferences.txt") return db::replaceValues(database, db::Store::Options, settingstext::kPreferences, settingstext::preferenceOptions(lines));
    if (name == "hidden-systems.txt") return db::replaceValues(database, db::Store::Options, settingstext::kHidden, settingstext::hiddenOptions(lines));
    if (name == "folder-tabs.txt") return db::replaceValues(database, db::Store::Options, settingstext::kFolderTabs, settingstext::folderTabOptions(lines));
    if (name == "core-associations.txt") return db::replaceValues(database, db::Store::Options, settingstext::kCores, settingstext::coreOptions(lines));
    return true;
}

}  // namespace

bool settingsTakenOver(db::Database &database) { return !db::meta(database, kSettingsDone).empty(); }

bool settings(db::Database &database, const std::string &directory) {
    if (settingsTakenOver(database)) return true;
    db::Transaction transaction(database);
    if (!transaction.ok()) return false;
    if (settingsTakenOver(database)) return true;   // the other process did it while we waited
    for (const char *name : {"preferences.txt", "hidden-systems.txt", "folder-tabs.txt", "core-associations.txt"})
        if (!importSettingsFile(database, directory, name)) return false;
    if (!db::setMeta(database, kSettingsDone, "done") || !transaction.commit()) return false;
    DebugLog::info("database: took over the settings");
    return true;
}

bool exportSettings(db::Database &database, const std::string &directory) {
    std::map<std::string, std::string> preferences, hidden, folderTabs, tgdb, screenScraper, seenTgdb, seenScreenScraper;
    if (!db::values(database, db::Store::Options, settingstext::kPreferences, preferences) ||
        !db::values(database, db::Store::Options, settingstext::kHidden, hidden) ||
        !db::values(database, db::Store::Options, settingstext::kFolderTabs, folderTabs) ||
        !db::values(database, db::Store::Secrets, "tgdb.", tgdb) || !db::values(database, db::Store::Secrets, "screenscraper.", screenScraper) ||
        !db::values(database, db::Store::Secrets, "seen.tgdb", seenTgdb) || !db::values(database, db::Store::Secrets, "seen.screenscraper", seenScreenScraper))
        return false;
    auto write = [&](const char *name, const std::string &text) {
        std::ofstream out(directory + "/" + name, std::ios::trunc);
        out << text;
        out.flush();
        return bool(out);
    };
    bool ok = write("preferences.txt", settingstext::preferenceText(preferences)) && write("hidden-systems.txt", settingstext::hiddenText(hidden)) &&
              write("folder-tabs.txt", settingstext::folderTabText(folderTabs));
    std::map<std::string, std::string> cores;
    ok = ok && db::values(database, db::Store::Options, settingstext::kCores, cores);
    if (ok && (!cores.empty() || access((directory + "/core-associations.txt").c_str(), F_OK) == 0)) {
        std::string text = "mister-pat core-associations 1\n";
        for (const auto &entry : cores) text += entry.first.substr(std::string(settingstext::kCores).size()) + "\t" + entry.second + "\n";
        ok = write("core-associations.txt", text);
    }
    std::map<std::string, std::string> slots, seenSlots;
    ok = ok && db::values(database, db::Store::Options, settingstext::kSlots, slots) && db::values(database, db::Store::Secrets, "seen.file.systems.conf", seenSlots);
    if (ok && (!slots.empty() || !seenSlots.empty())) {
        std::string text;
        for (const auto &entry : slots) text += entry.first.substr(std::string(settingstext::kSlots).size()) + " " + entry.second + "\n";
        ok = write("systems.conf", text);
    }
    // Keys only when the database ever had one (a removed key is written as removed); otherwise the file on the card is what there is.
    if (ok && (!tgdb.empty() || !seenTgdb.empty())) ok = write("thegamesdb-settings.ini", "apikey=\"" + tgdb["tgdb.api_key"] + "\"\n");
    if (ok && (!screenScraper.empty() || !seenScreenScraper.empty())) {
        std::string text;
        for (const auto &entry : screenScraper) {
            std::string escaped;
            for (char c : entry.second) { if (c == '"' || c == '\\') escaped += '\\'; escaped += c; }
            text += entry.first.substr(std::string("screenscraper.").size()) + "=\"" + escaped + "\"\n";
        }
        ok = write("screenscraper-fr-settings.ini", text);
    }
    return ok;
}

bool importGameList(db::Database &database, const std::string &directory, const db::Progress &progress,
                    const std::map<std::string, std::string> *known) {
    std::ifstream catalog(directory + "/catalog.tsv");
    std::string header;
    if (!catalog || !std::getline(catalog, header) || header != kGamesDbHeader) return true;   // no game list here (or an older layout): nothing to take over

    db::GameList list;
    list.fingerprint = fingerprint::of;
    list.mounted = isMounted;
    for (const auto &row : rowsOf(directory + "/roots.tsv", 2)) {
        const size_t id = size_t(std::atoi(row[0].c_str()));
        if (list.roots.size() <= id) list.roots.resize(id + 1);
        list.roots[id] = {row[1], row.size() >= 3 ? row[2] : std::string()};
    }
    // Reading what the ROMs are is the long part the first time (a scan has read them already).
    // What takes the time when a scan saves (Issue #12): asking for every file, the cache on the card, the database.
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto started = clock();
    romid::Cache ids;
    std::map<std::string, std::string> handed = known ? *known : std::map<std::string, std::string>();
    doubtCopies(database, directory, list, ids, handed);
    long total = 0, done = 0;
    for (const auto &row : rowsOf(directory + "/catalog.tsv", 8)) total += std::atol(row[5].c_str());
    const std::function<void()> read = [&] {
        if (progress && ++done % 25 == 0) progress(0.85f * std::min(1.0f, float(done) / float(std::max(1L, total))));
    };
    for (const auto &row : rowsOf(directory + "/catalog.tsv", 8)) {
        db::System system;
        system.key = row[0];
        system.name = row[1];
        system.group = row[2];
        system.core = row[3];
        system.discBased = row[4] == "1";
        system.count = std::atol(row[5].c_str());
        system.rootId = std::atoi(row[6].c_str());
        system.dir = row[7];
        list.systems.push_back(system);
        readList(directory, system.key, list, &system, &ids, read, &handed);
    }
    ids.save();
    const auto identified = clock();
    db::cache::persist();   // what was read of the files is worth minutes
    const auto persisted = clock();
    ids.report();
    for (const char *catalogue : kCatalogues)
        for (const auto &row : rowsOf(directory + "/" + catalogue, 3)) {
            db::Group group;
            group.name = row[0];
            group.count = std::atol(row[1].c_str());
            group.key = row[2];
            list.groups[catalogue].push_back(group);
            readList(directory, group.key, list);
        }
    const auto reported = clock();
    const bool stored = db::replaceGameList(database, list, progress ? db::Progress([&](float part) { progress(0.85f + 0.1f * part); }) : db::Progress());
    const auto ms = [](std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) {
        return std::to_string((long long)std::chrono::duration_cast<std::chrono::milliseconds>(to - from).count());
    };
    DebugLog::info("database: game list taken up in " + ms(started, clock()) + " ms (files " + ms(started, identified) + ", cache " +
                   ms(identified, persisted) + ", database " + ms(reported, clock()) + ")");
    return stored;
}

bool exportGameList(db::Database &database, const std::string &directory) {
    mkdir(directory.c_str(), 0755);
    if (DIR *d = opendir(directory.c_str())) {
        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tsv") == 0) unlink((directory + "/" + name).c_str());
        }
        closedir(d);
    }
    const std::vector<db::System> systems = db::systems(database);
    if (systems.empty()) return true;
    bool ok = true;
    auto writeList = [&](const std::string &key) {
        std::ofstream out(directory + "/" + key + ".tsv", std::ios::trunc);
        for (const db::FileRow &row : db::files(database, key)) out << row.rootId << '\t' << row.path << '\n';
        ok = ok && bool(out);
    };
    {
        std::ofstream out(directory + "/roots.tsv", std::ios::trunc);
        out << kGamesDbHeader << '\n';
        const std::vector<db::Root> roots = db::roots(database);
        for (size_t i = 0; i < roots.size(); ++i) out << i << '\t' << roots[i].path << '\t' << roots[i].probe << '\n';
        ok = ok && bool(out);
    }
    {
        std::ofstream out(directory + "/catalog.tsv", std::ios::trunc);
        out << kGamesDbHeader << '\n';
        for (const db::System &s : systems) {
            out << s.key << '\t' << s.name << '\t' << s.group << '\t' << s.core << '\t' << (s.discBased ? "1" : "0") << '\t' << s.count << '\t'
                << s.rootId << '\t' << s.dir << '\n';
            writeList(s.key);
        }
        ok = ok && bool(out);
    }
    for (const char *catalogue : kCatalogues) {
        const std::vector<db::Group> groups = db::groups(database, catalogue);
        if (groups.empty()) continue;
        std::ofstream out(directory + "/" + catalogue, std::ios::trunc);
        for (const db::Group &g : groups) {
            out << g.name << '\t' << g.count << '\t' << g.key << '\n';
            writeList(g.key);
        }
        ok = ok && bool(out);
    }
    return ok;
}

bool takenOver(db::Database &database) { return !db::meta(database, kDone).empty(); }

bool flatFiles(db::Database &database, const db::Progress &progress) {
    static thread_local bool running = false;
    if (running || !db::meta(database, kDone).empty()) return true;
    running = true;
    bool ok;
    {
        db::Transaction transaction(database);   // all or nothing; also keeps the other process out meanwhile
        ok = transaction.ok() && db::meta(database, kDone).empty();
        if (ok) {
            Favorites favorites;
            History history;
            Playlists playlists;
            VersionChoice choices;
            {
                storage::FlatFilesOnly flat;
                favorites.load();
                history.load();
                playlists.load();
                choices.load();
            }
            ok = importGameList(database, GameDatabase::kDirectory, progress) && favorites.storeIn(database) && history.storeIn(database) &&
                 playlists.storeIn(database) && choices.storeIn(database) && db::setMeta(database, kDone, "done") && transaction.commit();
            if (ok)
                DebugLog::info("database: took over " + std::to_string(db::systems(database).size()) + " systems, " +
                               std::to_string(favorites.size()) + " favorites, " + std::to_string(history.size()) + " recently played, " +
                               std::to_string(playlists.lists().size()) + " playlists");
            else
                DebugLog::error("database: the flat files could not be taken over");
        } else {
            ok = true;   // the other process did it while we waited
        }
    }
    running = false;
    return ok;
}

namespace {
bool exportPlaylists(db::Database &database, const std::string &directory) {
    const std::string folder = directory + "/playlists";
    mkdir(folder.c_str(), 0700);
    if (DIR *d = opendir(folder.c_str())) {
        while (dirent *entry = readdir(d)) unlink((folder + "/" + entry->d_name).c_str());   // "." and ".." stay
        closedir(d);
    }
    for (const db::List &list : db::lists(database, "playlist")) {
        std::ofstream title(folder + "/" + list.id + ".title.txt", std::ios::trunc), games(folder + "/" + list.id + ".games.txt", std::ios::trunc);
        title << list.name << '\n' << list.icon << '\n';
        for (const db::Entry &e : list.entries) games << e.system << '\t' << e.path << '\t' << e.name << '\n';
        title.flush();
        games.flush();
        if (!title || !games) return false;
    }
    return true;
}
}  // namespace

bool exportLists(db::Database &database, const std::string &directory) {
    if (!exportPlaylists(database, directory)) return false;
    const std::string versions = directory + "/version-choice.txt";
    unlink(versions.c_str());
    const std::vector<db::VersionRow> chosen = db::versionChoices(database);
    if (!chosen.empty()) {
        std::ofstream out(versions, std::ios::trunc);
        for (const db::VersionRow &row : chosen) out << row.system << '\t' << row.title << '\t' << row.path << '\n';
        out.flush();
        if (!out) return false;
    }
    const struct { const char *list, *file; } lists[] = {{"favorites", "favorites.txt"}, {"recent", "history.txt"}};
    for (const auto &one : lists) {
        std::ofstream out(directory + "/" + one.file, std::ios::trunc);
        for (const db::Entry &e : db::entries(database, one.list)) out << e.system << '\t' << e.path << '\t' << e.name << '\n';
        out.flush();
        if (!out) return false;
    }
    return true;
}

bool restored(db::Database &database, const std::string &marker, const std::string &directory) {
    std::ifstream in(marker);
    if (!in) return true;
    storage::FlatFilesOnly flatOnly;
    std::string name;
    while (std::getline(in, name)) {
        if (name == "favorites.txt") {
            Favorites favorites;
            if (favorites.load(directory + "/" + name) && !favorites.storeIn(database)) return false;
        } else if (name == "history.txt") {
            History history;
            if (history.load(directory + "/" + name) && !history.storeIn(database)) return false;
        } else if (name == "version-choice.txt") {
            VersionChoice choices;
            if (choices.load(directory + "/" + name) && !choices.storeIn(database)) return false;
        } else if (name.compare(0, 10, "playlists/") == 0) {
            // Only the playlists of the archive: the folder may still hold older ones from before the database.
            if (name.size() > 18 && name.compare(18, std::string::npos, ".title.txt") == 0) {
                Playlists playlists(directory + "/playlists");
                playlists.load();
                const Playlists::List *list = playlists.find(name.substr(10, 8));
                if (list) {
                    db::List out{list->id, "playlist", list->name, list->icon, {}};
                    for (const FavoriteEntry &e : list->entries) out.entries.push_back({e.system, e.path, e.name});
                    if (!db::writeList(database, out)) return false;
                }
            }
        } else if (name == "thegamesdb-settings.ini") {
            // Forget what the file said before: its owner then takes it over as it is (storage::changedByHand).
            if (!db::setValue(database, db::Store::Secrets, "seen.tgdb", "-")) return false;
        } else if (name == "screenscraper-fr-settings.ini") {
            if (!db::setValue(database, db::Store::Secrets, "seen.screenscraper", "-")) return false;
        } else if (!importSettingsFile(database, directory, name)) {
            return false;
        }
    }
    DebugLog::info("database: took over the restored files");
    return ::unlink(marker.c_str()) == 0;
}

}  // namespace dbimport
