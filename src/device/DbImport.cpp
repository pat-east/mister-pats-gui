#include "DbImport.h"

#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

#include "DebugLog.h"
#include "Favorites.h"
#include "GameDatabase.h"
#include "History.h"
#include "Playlists.h"
#include "Storage.h"
#include "Version.h"
#include "VersionChoice.h"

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

bool readList(const std::string &directory, const std::string &key, db::GameList &list) {
    std::vector<db::FileRow> &rows = list.lists[key];
    for (const auto &row : rowsOf(directory + "/" + key + ".tsv", 2)) {
        db::FileRow file;
        file.rootId = std::atoi(row[0].c_str());
        file.path = row[1];
        rows.push_back(file);
    }
    return true;
}

}  // namespace

bool importGameList(db::Database &database, const std::string &directory) {
    std::ifstream catalog(directory + "/catalog.tsv");
    std::string header;
    if (!catalog || !std::getline(catalog, header) || header != kGamesDbHeader) return true;   // no game list here (or an older layout): nothing to take over

    db::GameList list;
    for (const auto &row : rowsOf(directory + "/roots.tsv", 2)) {
        const size_t id = size_t(std::atoi(row[0].c_str()));
        if (list.roots.size() <= id) list.roots.resize(id + 1);
        list.roots[id] = {row[1], row.size() >= 3 ? row[2] : std::string()};
    }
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
        readList(directory, system.key, list);
    }
    for (const char *catalogue : kCatalogues)
        for (const auto &row : rowsOf(directory + "/" + catalogue, 3)) {
            db::Group group;
            group.name = row[0];
            group.count = std::atol(row[1].c_str());
            group.key = row[2];
            list.groups[catalogue].push_back(group);
            readList(directory, group.key, list);
        }
    return db::replaceGameList(database, list);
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

bool flatFiles(db::Database &database) {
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
            ok = importGameList(database, GameDatabase::kDirectory) && favorites.storeIn(database) && history.storeIn(database) &&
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

bool exportLists(db::Database &database, const std::string &directory) {
    const struct { const char *list, *file; } lists[] = {{"favorites", "favorites.txt"}, {"recent", "history.txt"}};
    for (const auto &one : lists) {
        std::ofstream out(directory + "/" + one.file, std::ios::trunc);
        for (const db::Entry &e : db::entries(database, one.list)) out << e.system << '\t' << e.path << '\t' << e.name << '\n';
        out.flush();
        if (!out) return false;
    }
    return true;
}

bool restoredLists(db::Database &database, const std::string &marker, const std::string &directory) {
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
        }
    }
    DebugLog::info("database: took over the restored lists");
    return ::unlink(marker.c_str()) == 0;
}

}  // namespace dbimport
