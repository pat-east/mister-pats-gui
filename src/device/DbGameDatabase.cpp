#include "DbGameDatabase.h"
#include "RomId.h"
#include "SkippedFolders.h"

#include <set>
#include <cstdio>
#include <sstream>
#include <strings.h>
#include <algorithm>
#include <unistd.h>

#include "DbImport.h"
#include "DebugLog.h"

db::Database *DbGameDatabase::database() const {
    db::Database *d = db::open(file_);
    if (d && takeOver_) dbimport::flatFiles(*d);
    return d;
}

bool DbGameDatabase::exists() const {
    db::Database *d = database();
    return d && !db::systems(*d).empty();
}

bool DbGameDatabase::load() {
    roots_.clear();
    systems_.clear();
    missingRoots_.clear();
    rootsMoved_ = false;
    error_.clear();
    db::Database *d = database();
    if (!d) { error_ = "the database cannot be opened"; return false; }

    std::vector<Root> recorded;
    for (const db::Root &root : db::roots(*d)) {
        Root entry;
        entry.path = root.path;
        entry.probe = root.probe;
        recorded.push_back(entry);
    }
    resolveRoots(recorded);
    skips_.clear();
    const std::map<std::string, std::vector<std::string>> folders = db::skippedFolders(*d);

    for (const db::System &stored : db::systems(*d)) {
        DatabaseSystem system;
        system.key = stored.key;
        system.name = stored.name;
        system.group = stored.group;
        system.core = stored.core;
        system.discBased = stored.discBased;
        system.count = size_t(stored.count);
        const size_t rootId = size_t(stored.rootId);
        if (rootId < roots_.size() && !roots_[rootId].empty()) system.dir = roots_[rootId] + "/" + stored.dir;
        const auto rules = folders.find(stored.key);
        if (rules != folders.end()) {
            std::vector<std::string> needles;
            for (const std::string &folder : rules->second) needles.push_back(skipped::needle(stored.dir, folder));
            for (const db::FileRow &row : db::files(*d, stored.key))
                for (const std::string &needle : needles)
                    if (skipped::matches(row.path, needle)) { ++system.skipped; break; }
            skips_.insert(skips_.end(), needles.begin(), needles.end());
        }
        if (system.count) systems_.push_back(system);
    }
    std::stable_sort(systems_.begin(), systems_.end(), [](const DatabaseSystem &a, const DatabaseSystem &b) {
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    static std::string said;   // the API service loads again and again: only a change is worth a line
    const std::string loaded = "database: loaded " + std::to_string(systems_.size()) + " systems, " + std::to_string(totalGames()) + " games";
    if (loaded != said) DebugLog::info(said = loaded);
    if (systems_.empty()) error_ = "no game list yet";
    return !systems_.empty();
}

std::vector<std::string> DbGameDatabase::pathsFor(const std::string &key) const {
    std::vector<std::string> paths;
    db::Database *d = database();
    if (!d) return paths;
    for (const db::FileRow &row : db::files(*d, key)) {
        const size_t id = size_t(row.rootId);
        if (id < roots_.size() && !roots_[id].empty()) paths.push_back(roots_[id] + "/" + row.path);
    }
    return paths;
}

std::vector<std::string> DbGameDatabase::shownPathsFor(const std::string &key) const {
    std::vector<std::string> paths;
    db::Database *d = database();
    if (!d) return paths;
    std::set<std::string> seen;   // ROM ids
    for (const db::FileRow &row : db::files(*d, key)) {
        const size_t id = size_t(row.rootId);
        if (id >= roots_.size() || roots_[id].empty() || leftOut(row.path) || (romid::interchangeable(row.romId, row.path) && !seen.insert(row.romId).second)) continue;
        paths.push_back(roots_[id] + "/" + row.path);
    }
    return paths;
}

bool DbGameDatabase::leftOut(const std::string &path) const {
    for (const std::string &needle : skips_)
        if (skipped::matches(path, needle)) return true;
    return false;
}

void DbGameDatabase::savedRomIds(const std::string &key, RomIds &ids) const {
    db::Database *d = database();
    if (!d) return;
    for (const db::FileRow &row : db::files(*d, key)) {
        const size_t id = size_t(row.rootId);
        if (id < roots_.size() && !roots_[id].empty()) ids[roots_[id] + "/" + row.path] = row.romId;
    }
}

GameEntries DbGameDatabase::entriesFor(const std::string &key) const {
    GameEntries out;
    db::Database *d = database();
    if (!d) return out;
    db::Listing listing = db::listing(*d, key);
    for (db::ListedFile &file : listing.files) {
        const size_t id = size_t(file.rootId);
        if (id < roots_.size() && !roots_[id].empty()) out.files.emplace(roots_[id] + "/" + file.path, std::move(file.game));
    }
    for (auto &game : listing.games) {
        GameEntries::Entry &entry = out.entries[game.first];
        entry.name = std::move(game.second.name);
        entry.title = std::move(game.second.title);
        entry.media = std::move(game.second.media);
        std::istringstream former(game.second.former);
        for (std::string line; std::getline(former, line);) if (!line.empty()) entry.former.push_back(line);
    }
    return out;
}

std::vector<DatabaseGroup> DbGameDatabase::groupsFor(const std::string &file) const {
    std::vector<DatabaseGroup> out;
    db::Database *d = database();
    if (!d) return out;
    for (const db::Group &stored : db::groups(*d, file)) {
        DatabaseGroup group;
        group.name = stored.name;
        group.count = size_t(stored.count);
        group.key = stored.key;
        out.push_back(group);
    }
    return out;
}

bool DbGameDatabase::finishCommit() {
    if (!GameDatabase::finishCommit()) return false;   // the scan's result, in the working directory
    const RomIds known = std::move(knownRomIds_);
    knownRomIds_.clear();
    db::Database *d = database();
    if (!d || !dbimport::importGameList(*d, directory_, db::Progress(), &known)) {
        error_ = "the game list could not be written to the database";
        return false;
    }
    return true;
}

// The stored list as files, GameDatabase's own change on them, and back.
bool DbGameDatabase::amend(const std::function<bool(GameDatabase &)> &change, const std::string &rereadPath, const std::string &rereadSystem) {
    error_.clear();
    db::Database *d = database();
    const std::string directory = directory_ + ".amend";
    if (!d || !dbimport::exportGameList(*d, directory)) { error_ = "the game list cannot be read from the database"; return false; }
    GameDatabase files(directory);
    if (!files.load()) { error_ = files.lastError(); return false; }
    if (!change(files)) { error_ = files.lastError(); return false; }
    RomIds known;
    for (const DatabaseSystem &system : files.systems())
        if (system.key != rereadSystem) savedRomIds(system.key, known);
    for (auto it = known.begin(); it != known.end();)   // the changed game, and what lies in it when it is a folder or a zip
        it = !rereadPath.empty() && (it->first == rereadPath || it->first.compare(0, rereadPath.size() + 1, rereadPath + "/") == 0) ? known.erase(it) : std::next(it);
    if (!dbimport::importGameList(*d, directory, db::Progress(), &known)) { error_ = "the game list could not be written to the database"; return false; }
    load();
    return true;
}

bool DbGameDatabase::amendArcade(const ArcadeChange &change, bool *changed) {
    return amend([&](GameDatabase &files) { return files.amendArcade(change, changed); }, "", "Arcade");
}

bool DbGameDatabase::amendSystem(const std::string &systemKey, const std::string &gamePath, bool *listed) {
    return amend([&](GameDatabase &files) { return files.amendSystem(systemKey, gamePath, listed); }, gamePath, "");
}

bool DbGameDatabase::removeSystemGame(const std::string &systemKey, const std::string &gamePath, bool *removed) {
    return amend([&](GameDatabase &files) { return files.removeSystemGame(systemKey, gamePath, removed); }, gamePath, "");
}
