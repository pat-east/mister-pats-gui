#include "GameDatabase.h"

#include "GameFolders.h"
#include <strings.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#include "ArcadeGroups.h"
#include "DbGameDatabase.h"
#include "Storage.h"
#include "DebugLog.h"
#include "SafeFileWrite.h"
#include "Version.h"

namespace {

const char *kCatalogFile = "catalog.tsv";
const char *kRootsFile = "roots.tsv";

// Bumped when the layout changes, so an old database is rebuilt rather than misread.
// 2 added the probe column to roots.tsv. 3 stores a system's directory the same way a game's
// path is stored — root id plus what is relative to it — instead of baking in an absolute
// path at scan time, which a drive moving to a different mount point then left stale even
// though every actual game path re-resolved correctly around it. 4 adds Arcade as a system
// with no core, plus its group catalogues and per-group game lists (see writeGroupList).
const char *kHeader = kGamesDbHeader;

// In the order MiSTer itself would use them. It creates usb0 through usb7 as empty
// directories whether or not anything is mounted there, which is exactly why a root is
// recognised by the library on it rather than by its path existing.
const char *kMountPoints[] = {
    "/media/fat",  "/media/usb0", "/media/usb1", "/media/usb2", "/media/usb3",
    "/media/usb4", "/media/usb5", "/media/usb6", "/media/usb7",
};

std::vector<std::string> splitTabs(const std::string &line) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        const size_t tab = line.find('\t', start);
        out.push_back(line.substr(start, tab - start));
        if (tab == std::string::npos) break;
        start = tab + 1;
    }
    return out;
}

bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool makeDirectory(const std::string &path) {
    if (mkdir(path.c_str(), 0777) == 0) return true;
    return isDirectory(path);
}

void removeTsvFiles(const std::string &directory) {
    DIR *d = opendir(directory.c_str());
    if (!d) return;

    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tsv") == 0)
            unlink((directory + "/" + name).c_str());
    }
    closedir(d);
}

void removeGenerationDirectory(const std::string &directory);   // forward, for the recursion below

// Anything that is not one of gamesdb's own .tsv files, encountered while clearing a whole
// generation of it out. Nothing is meant to put anything else there — MediaScraper's index
// cache did, once, and left a subdirectory removeTsvFiles() did not know to touch, which was
// enough to make rename() refuse to replace the directory ever again on every rebuild after
// the first. One misplaced file should not be able to do that again.
void removeStragglers(const std::string &directory) {
    DIR *d = opendir(directory.c_str());
    if (!d) return;

    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name == "." || name == "..") continue;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tsv") == 0) continue;

        const std::string full = directory + "/" + name;
        if (isDirectory(full)) removeGenerationDirectory(full);
        else unlink(full.c_str());
    }
    closedir(d);
}

// Synchronous, so only used on the rare path where an old generation is still sitting there
// unpruned when a new one needs the same name. The ordinary path never calls this — that is
// the whole point of pruneOldGenerationStep().
void removeGenerationDirectory(const std::string &directory) {
    removeTsvFiles(directory);
    removeStragglers(directory);
    rmdir(directory.c_str());
}

// A tab or a newline in a path would split the record and silently corrupt everything after
// it. Such filenames are pathological but not impossible, and dropping one entry beats
// producing a database that cannot be parsed.
bool storable(const std::string &path) {
    return path.find('\t') == std::string::npos && path.find('\n') == std::string::npos &&
           path.find('\r') == std::string::npos;
}

} // namespace

// An unused mount point is an empty directory, not an absent one, so existence says nothing.
// Contents do: a volume with anything at all on it is worth looking at, and one with nothing
// is a mount point waiting for a drive.
bool hasContents(const std::string &path) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;

    bool anything = false;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        anything = true;
        break;
    }
    closedir(d);
    return anything;
}

// Used only to accept a *fallback* match for a root that was not found where it was recorded
// (see resolveRoots()) — a bar hasContents() does not clear. A not-yet-installed system still
// gets an empty scaffolding directory from Console Mode (an NES folder with nothing but a
// palette file, say), which is "has contents" but nowhere near a real library. Counting past
// a handful of entries is enough to tell those apart without needing to know what a real
// count should be, and cheap: readdir() stops as soon as the threshold is reached.
bool looksSubstantial(const std::string &path, int minEntries) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;

    int count = 0;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        if (++count >= minEntries) break;
    }
    closedir(d);
    return count >= minEntries;
}

std::vector<std::string> GameDatabase::mountPoints() {
    std::vector<std::string> found;
    for (const char *candidate : kMountPoints)
        if (isDirectory(candidate) && hasContents(candidate)) found.push_back(candidate);
    return found;
}

std::string GameDatabase::pathOf(const std::string &file) const {
    return directory_ + "/" + file;
}

std::string GameDatabase::stagingPathOf(const std::string &file) const {
    return stagingDirectory() + "/" + file;
}

bool GameDatabase::exists() const {
    std::ifstream in(pathOf(kCatalogFile));
    if (!in) return false;

    std::string header;
    std::getline(in, header);
    return header == kHeader;
}

size_t GameDatabase::totalGames() const {
    size_t total = 0;
    for (const DatabaseSystem &system : systems_) total += system.shown();
    return total;
}

namespace {

// A drive that is still mounting right after boot looks, for a moment, exactly like one that
// genuinely is not there — the mount point directory exists either way. Giving the recorded
// location a few short retries before treating it as gone matters more here than it looks:
// the fallback search below would otherwise go looking for the same probe directory on every
// *other* mount point, including /media/fat, where a not-yet-installed system's own empty
// scaffolding directory (created by Console Mode for every known core) can satisfy the same
// isDirectory() check and get a whole root silently, permanently pointed at the wrong drive
// for the rest of the session.
// Measured on a real device: a marginal USB bridge can disconnect and re-enumerate once
// during boot, with the filesystem not actually mounted until ~15s in. 24 * 500ms comfortably
// covers that, and it is only ever paid once, by whichever root is not ready yet — a root
// that is already there resolves on the first, immediate attempt.
constexpr int kSettleAttempts = 24;
constexpr int kSettleDelayUs = 500000;   // ~12s worst case per not-yet-ready root

// How much content a fallback candidate must have to be trusted — see looksSubstantial().
constexpr int kSubstantialEntries = 5;

} // namespace

void GameDatabase::resolveRoots(const std::vector<Root> &recorded) {
    roots_.assign(recorded.size(), std::string());
    missingRoots_.clear();
    rootsMoved_ = false;

    for (size_t i = 0; i < recorded.size(); ++i) {
        const Root &root = recorded[i];
        if (root.path.empty()) continue;

        // An added folder never moves and is not waited for: a share that is not mounted keeps its games in the list.
        if (root.probe.empty() || gamefolders::contains(gamefolders::current().custom, root.path)) {
            roots_[i] = root.path;
            continue;
        }

        // Still where it was. The common case, and the only one that costs nothing once the
        // drive has settled.
        bool stillThere = false;
        for (int attempt = 0; attempt < kSettleAttempts; ++attempt) {
            if (attempt > 0) usleep(kSettleDelayUs);
            if (isDirectory(root.path + "/" + root.probe)) { stillThere = true; break; }
        }
        if (stillThere) {
            roots_[i] = root.path;
            continue;
        }

        // The drive order changed. Look for the same library somewhere else — but only
        // somewhere that actually looks like it, not a same-named placeholder directory.
        // Re-scanned now rather than trusting the snapshot from construction time: this
        // object is built at process startup, and the drive that is about to be found here
        // may not have finished enumerating yet at that point, even after the settle wait
        // above got the *recorded* location itself checked repeatedly.
        if (!candidatesPinned_) candidates_ = mountPoints();
        for (const std::string &candidate : candidates_) {
            if (root.path == candidate) continue;
            if (!looksSubstantial(candidate + "/" + root.probe, kSubstantialEntries)) continue;

            roots_[i] = candidate;
            rootsMoved_ = true;

            char line[256];
            std::snprintf(line, sizeof(line), "root moved: %s is now %s (matched by %s)",
                         root.path.c_str(), candidate.c_str(), root.probe.c_str());
            DebugLog::warn(line);
            break;
        }

        if (roots_[i].empty()) {
            missingRoots_.push_back(root.path);

            char line[256];
            std::snprintf(line, sizeof(line),
                         "root not found: %s (looked for %s on every mount point — its "
                         "games will not appear)",
                         root.path.c_str(), root.probe.c_str());
            DebugLog::warn(line);
        }
    }
}

bool GameDatabase::load() {
    roots_.clear();
    systems_.clear();
    missingRoots_.clear();
    rootsMoved_ = false;
    error_.clear();

    std::vector<Root> recorded;
    {
        std::ifstream in(pathOf(kRootsFile));
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            const std::vector<std::string> field = splitTabs(line);
            if (field.size() < 2) continue;

            const size_t id = size_t(std::atoi(field[0].c_str()));
            if (recorded.size() <= id) recorded.resize(id + 1);
            recorded[id].path = field[1];
            if (field.size() >= 3) recorded[id].probe = field[2];
        }
    }
    resolveRoots(recorded);

    std::ifstream in(pathOf(kCatalogFile));
    if (!in) {
        error_ = "no catalogue at " + pathOf(kCatalogFile);
        return false;
    }

    std::string line;
    std::getline(in, line);
    if (line != kHeader) {
        error_ = "database written by a different version, rebuild it";
        DebugLog::warn(error_);
        return false;
    }

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> field = splitTabs(line);
        if (field.size() < 8) continue;

        DatabaseSystem system;
        system.key = field[0];
        system.name = field[1];
        system.group = field[2];
        system.core = field[3];
        system.discBased = field[4] == "1";
        system.count = size_t(std::atoi(field[5].c_str()));

        // Same resolution a game's own path gets (see pathsFor) — left empty, not guessed
        // at, when the root it belongs to did not resolve, so a caller does not end up
        // treating an unresolved system as though it lived at some root-less relative path.
        const size_t rootId = size_t(std::atoi(field[6].c_str()));
        if (rootId < roots_.size() && !roots_[rootId].empty())
            system.dir = roots_[rootId] + "/" + field[7];

        if (system.count) systems_.push_back(system);
    }

    // The order of the Systems tab: by name, as the user reads it. A full scan writes the systems in another order, and a partial scan writes
    // the systems it carries over first and the rebuilt ones after them, so the file's order cannot be relied on.
    std::stable_sort(systems_.begin(), systems_.end(), [](const DatabaseSystem &a, const DatabaseSystem &b) {
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });


    char summary[160];
    std::snprintf(summary, sizeof(summary), "loaded: %zu systems, %zu games, %zu roots%s",
                 systems_.size(), totalGames(), roots_.size(),
                 missingRoots_.empty() ? "" : " (a root is missing)");
    DebugLog::info(summary);
    return !systems_.empty();
}

std::vector<std::string> GameDatabase::pathsFor(const std::string &key) const {
    std::vector<std::string> paths;
    std::ifstream in(pathOf(key + ".tsv"));
    if (!in) return paths;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> field = splitTabs(line);
        if (field.size() < 2) continue;

        const size_t id = size_t(std::atoi(field[0].c_str()));
        if (id >= roots_.size() || roots_[id].empty()) continue;
        paths.push_back(roots_[id] + "/" + field[1]);
    }

    return paths;
}

int GameDatabase::rootIdFor(const std::string &absolutePath) const {
    int best = -1;
    size_t bestLength = 0;

    for (size_t i = 0; i < writing_.size(); ++i) {
        const std::string &root = writing_[i].path;
        if (root.empty() || !gamefolders::below(absolutePath, root)) continue;
        if (root.size() > bestLength) { best = int(i); bestLength = root.size(); }
    }

    return best;
}

bool GameDatabase::beginWrite(const std::vector<std::string> &roots) {
    error_.clear();
    pending_.clear();

    writing_.clear();
    for (const std::string &root : roots) {
        Root entry;
        entry.path = root;
        writing_.push_back(entry);
    }

    if (!makeDirectory(stagingDirectory())) {
        error_ = "cannot create " + stagingDirectory();
        return false;
    }

    // Clear whatever an earlier aborted run left staged. The live database is not touched.
    removeTsvFiles(stagingDirectory());
    return true;
}

bool GameDatabase::writeList(const std::string &key, const std::vector<std::string> &paths,
                             size_t &written) {
    written = 0;
    if (paths.empty()) return true;

    std::ofstream out(stagingPathOf(key + ".tsv"), std::ios::trunc);
    if (!out) {
        error_ = "cannot write " + stagingPathOf(key + ".tsv");
        return false;
    }

    for (const std::string &path : paths) {
        const int id = rootIdFor(path);
        if (id < 0 || !storable(path)) continue;

        // +1 for the separating slash, which belongs to neither side.
        const std::string relative = path.substr(writing_[size_t(id)].path.size() + 1);
        out << id << "\t" << relative << "\n";
        ++written;
    }
    return true;
}

bool GameDatabase::writeGroupList(const std::string &key,
                                  const std::vector<std::string> &paths) {
    size_t written = 0;
    return writeList(key, paths, written);
}

bool GameDatabase::writeGroupCatalog(const std::string &file,
                                     const std::vector<DatabaseGroup> &groups) {
    std::ofstream out(stagingPathOf(file), std::ios::trunc);
    if (!out) {
        error_ = "cannot write " + stagingPathOf(file);
        return false;
    }
    for (const DatabaseGroup &group : groups)
        out << group.name << "\t" << group.count << "\t" << group.key << "\n";
    return true;
}

std::vector<DatabaseGroup> GameDatabase::groupsFor(const std::string &file) const {
    std::vector<DatabaseGroup> groups;

    std::ifstream in(pathOf(file));
    if (!in) return groups;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> field = splitTabs(line);
        if (field.size() < 3) continue;

        DatabaseGroup group;
        group.name = field[0];
        group.count = size_t(std::atoi(field[1].c_str()));
        group.key = field[2];
        groups.push_back(group);
    }
    return groups;
}

bool GameDatabase::writeSystem(const DatabaseSystem &system,
                               const std::vector<std::string> &paths) {
    size_t written = 0;
    if (!writeList(system.key, paths, written)) return false;
    if (!written) return true;

    DatabaseSystem recorded = system;
    recorded.count = written;
    pending_.push_back(recorded);
    return true;
}

// ---- amendArcade: the saved Arcade lists follow a change without a scan.

namespace {

// One row of a game list as it is on disk: "<root id>\t<path relative to that root>", and the path it stands for when the root is
// connected now (empty when not: such a row is kept untouched).
struct ListRow {
    std::string raw;
    std::string key;   // absolute path, or the relative one for a row on a drive that is not here: only its file name orders it
    std::string absolute;
};

}  // namespace

bool GameDatabase::amendSystem(const std::string &systemKey, const std::string &gamePath, bool *listedOut) {
    using arcadegroups::nameLess;
    error_.clear();
    if (listedOut) *listedOut = false;
    if (roots_.empty()) { error_ = "no database is loaded"; return false; }

    const DatabaseSystem *system = nullptr;
    for (const DatabaseSystem &candidate : systems_)
        if (strcasecmp(candidate.key.c_str(), systemKey.c_str()) == 0) { system = &candidate; break; }
    if (!system || !storable(gamePath)) return true;

    int id = -1;
    size_t bestLength = 0;
    for (size_t i = 0; i < roots_.size(); ++i) {
        const std::string &root = roots_[i];
        if (root.empty() || gamePath.size() <= root.size() || gamePath.compare(0, root.size(), root) != 0 || gamePath[root.size()] != '/') continue;
        if (root.size() > bestLength) { id = int(i); bestLength = root.size(); }
    }
    if (id < 0) return true;
    const std::string row = std::to_string(id) + "\t" + gamePath.substr(roots_[size_t(id)].size() + 1);

    // The list: rows as they are, the new one after the last that sorts before it.
    std::vector<std::string> rows;
    std::vector<std::string> keys;   // absolute path or the relative one, for the order
    {
        std::ifstream in(pathOf(system->key + ".tsv"));
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            const std::vector<std::string> field = splitTabs(line);
            if (field.size() < 2) continue;
            rows.push_back(field[0] + "\t" + field[1]);
            keys.push_back(field[1]);
        }
    }
    for (const std::string &r : rows)
        if (strcasecmp(r.c_str(), row.c_str()) == 0) { if (listedOut) *listedOut = true; return true; }
    size_t at = 0;
    const std::string newKey = row.substr(row.find('\t') + 1);
    while (at < rows.size() && !nameLess(newKey, keys[at])) ++at;
    rows.insert(rows.begin() + long(at), row);
    std::string text;
    for (const std::string &r : rows) text += r + "\n";
    if (!SafeFileWrite::atomicWrite(pathOf(system->key + ".tsv"), text)) { error_ = "cannot write " + pathOf(system->key + ".tsv"); return false; }

    // The count in the catalogue (written after the list, so a stop half way never names a missing row).
    std::vector<std::string> lines;
    {
        std::ifstream in(pathOf(kCatalogFile));
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }
    for (std::string &line : lines) {
        std::vector<std::string> field = splitTabs(line);
        if (field.size() < 8 || strcasecmp(field[0].c_str(), system->key.c_str()) != 0) continue;
        field[5] = std::to_string(rows.size());
        line.clear();
        for (size_t i = 0; i < field.size(); ++i) line += (i ? "\t" : "") + field[i];
    }
    std::string catalogue;
    for (const std::string &line : lines) catalogue += line + "\n";
    if (!SafeFileWrite::atomicWrite(pathOf(kCatalogFile), catalogue)) { error_ = "cannot write " + pathOf(kCatalogFile); return false; }
    if (listedOut) *listedOut = true;
    load();
    return true;
}

bool GameDatabase::removeSystemGame(const std::string &systemKey, const std::string &gamePath, bool *removedOut) {
    error_.clear();
    if (removedOut) *removedOut = false;
    if (roots_.empty()) { error_ = "no database is loaded"; return false; }
    const DatabaseSystem *system = nullptr;
    for (const DatabaseSystem &candidate : systems_)
        if (strcasecmp(candidate.key.c_str(), systemKey.c_str()) == 0) { system = &candidate; break; }
    if (!system) return true;

    int id = -1;
    size_t bestLength = 0;
    for (size_t i = 0; i < roots_.size(); ++i) {
        const std::string &root = roots_[i];
        if (root.empty() || gamePath.size() <= root.size() || gamePath.compare(0, root.size(), root) != 0 || gamePath[root.size()] != '/') continue;
        if (root.size() > bestLength) { id = int(i); bestLength = root.size(); }
    }
    if (id < 0) return true;
    const std::string row = std::to_string(id) + "\t" + gamePath.substr(roots_[size_t(id)].size() + 1);

    std::vector<std::string> rows;
    bool found = false;
    {
        std::ifstream in(pathOf(system->key + ".tsv"));
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            const std::vector<std::string> field = splitTabs(line);
            if (field.size() < 2) continue;
            const std::string current = field[0] + "\t" + field[1];
            if (strcasecmp(current.c_str(), row.c_str()) == 0) { found = true; continue; }
            rows.push_back(current);
        }
    }
    if (!found) return true;
    std::string text;
    for (const std::string &r : rows) text += r + "\n";
    if (!SafeFileWrite::atomicWrite(pathOf(system->key + ".tsv"), text)) { error_ = "cannot write " + pathOf(system->key + ".tsv"); return false; }

    std::vector<std::string> lines;
    {
        std::ifstream in(pathOf(kCatalogFile));
        std::string line;
        while (std::getline(in, line)) lines.push_back(line);
    }
    for (std::string &line : lines) {
        std::vector<std::string> field = splitTabs(line);
        if (field.size() < 8 || strcasecmp(field[0].c_str(), system->key.c_str()) != 0) continue;
        field[5] = std::to_string(rows.size());
        line.clear();
        for (size_t i = 0; i < field.size(); ++i) line += (i ? "\t" : "") + field[i];
    }
    std::string catalogue;
    for (const std::string &line : lines) catalogue += line + "\n";
    if (!SafeFileWrite::atomicWrite(pathOf(kCatalogFile), catalogue)) { error_ = "cannot write " + pathOf(kCatalogFile); return false; }
    if (removedOut) *removedOut = true;
    load();
    return true;
}

bool GameDatabase::amendArcade(const ArcadeChange &change, bool *changedOut) {
    using arcadegroups::bucketKey;
    using arcadegroups::groupKey;
    using arcadegroups::nameLess;

    error_.clear();
    if (changedOut) *changedOut = false;
    if (roots_.empty()) {
        error_ = "no database is loaded";
        return false;
    }
    bool changed = false;

    auto resolvedRoot = [this](const std::string &absolute) {
        int best = -1;
        size_t bestLength = 0;
        for (size_t i = 0; i < roots_.size(); ++i) {
            const std::string &root = roots_[i];
            if (root.empty() || absolute.size() <= root.size() || absolute.compare(0, root.size(), root) != 0 || absolute[root.size()] != '/') continue;
            if (root.size() > bestLength) { best = int(i); bestLength = root.size(); }
        }
        return best;
    };
    auto makeRow = [&](const std::string &absolute, ListRow &row) {
        const int id = resolvedRoot(absolute);
        if (id < 0 || !storable(absolute)) return false;
        row.raw = std::to_string(id) + "\t" + absolute.substr(roots_[size_t(id)].size() + 1);
        row.key = absolute;
        row.absolute = absolute;
        return true;
    };
    auto readRows = [&](const std::string &key) {
        std::vector<ListRow> rows;
        std::ifstream in(pathOf(key + ".tsv"));
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            const std::vector<std::string> field = splitTabs(line);
            if (field.size() < 2) continue;
            ListRow row;
            row.raw = field[0] + "\t" + field[1];
            const size_t id = size_t(std::atoi(field[0].c_str()));
            if (id < roots_.size() && !roots_[id].empty()) {
                row.absolute = roots_[id] + "/" + field[1];
                row.key = row.absolute;
            } else {
                row.key = field[1];
            }
            rows.push_back(std::move(row));
        }
        return rows;
    };
    // After the first row that sorts after it, so a list stays in the order a scan writes it.
    auto insertRow = [](std::vector<ListRow> &rows, ListRow row) {
        size_t at = 0;
        while (at < rows.size() && !nameLess(row.key, rows[at].key)) ++at;
        rows.insert(rows.begin() + long(at), std::move(row));
    };
    auto rowsText = [](const std::vector<ListRow> &rows) {
        std::string out;
        for (const ListRow &r : rows) out += r.raw + "\n";
        return out;
    };
    auto sameRows = [](const std::vector<ListRow> &a, const std::vector<ListRow> &b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].raw != b[i].raw) return false;
        return true;
    };
    auto fail = [&](const std::string &file) {
        error_ = "cannot write " + pathOf(file);
        return false;
    };

    std::set<std::string> drop(change.remove.begin(), change.remove.end());
    for (const ArcadeChange::Game &g : change.add) drop.insert(g.path);

    // Arcade.tsv itself.
    const std::vector<ListRow> before = readRows("Arcade");
    std::vector<ListRow> rows;
    std::set<std::string> listedBefore;
    for (const ListRow &r : before) {
        if (!r.absolute.empty() && drop.count(r.absolute)) { listedBefore.insert(r.absolute); continue; }
        rows.push_back(r);
    }
    std::vector<ArcadeChange::Game> adds;
    for (const ArcadeChange::Game &g : change.add) {
        ListRow row;
        if (!makeRow(g.path, row)) continue;   // on a drive this database does not know: a scan will find it
        insertRow(rows, std::move(row));
        adds.push_back(g);
    }

    // The group lists. A game that was not listed before cannot be in one, so a first listing reads none of them.
    struct Group {
        DatabaseGroup info;
        std::vector<ListRow> rows, original;   // `original`: as read, so an unchanged list is not written again
        bool loaded = false, dirty = false, isNew = false;
    };
    struct Kind {
        const char *prefix;
        const char *file;
        bool byManufacturer;
        std::vector<Group> groups;
        bool catalogDirty = false;
    };
    Kind kinds[2] = {{"Arcade-Manufacturer-", kArcadeManufacturers, true, {}, false},
                     {"Arcade-Category-", kArcadeCategories, false, {}, false}};
    for (Kind &kind : kinds)
        for (const DatabaseGroup &g : groupsFor(kind.file)) {
            Group group;
            group.info = g;
            kind.groups.push_back(std::move(group));
        }

    for (Kind &kind : kinds) {
        if (!listedBefore.empty()) {
            for (Group &group : kind.groups) {
                group.rows = readRows(group.info.key);
                group.original = group.rows;
                group.loaded = true;
                std::vector<ListRow> kept;
                for (const ListRow &r : group.rows) {
                    if (!r.absolute.empty() && drop.count(r.absolute)) continue;
                    kept.push_back(r);
                }
                if (kept.size() != group.rows.size()) { group.rows = std::move(kept); group.dirty = true; }
            }
        }
        for (const ArcadeChange::Game &g : adds) {
            const std::string name = kind.byManufacturer ? (g.manufacturer.empty() ? "(Unknown)" : g.manufacturer)
                                                          : (g.category.empty() ? "(Uncategorized)" : g.category);
            Group *target = nullptr;
            for (Group &group : kind.groups)
                if (bucketKey(group.info.name) == bucketKey(name)) { target = &group; break; }
            if (!target) {
                std::set<std::string> used;
                for (const Group &group : kind.groups) {
                    std::string lower = group.info.key;
                    for (char &c : lower)
                        if (c >= 'A' && c <= 'Z') c = char(c + 32);
                    used.insert(lower);
                }
                Group group;
                group.info.name = name;
                group.info.key = groupKey(kind.prefix, name, used);
                group.loaded = true;
                group.isNew = true;
                // the catalogue is ordered the way a scan writes it: by the group's normalised name
                size_t at = 0;
                while (at < kind.groups.size() && bucketKey(kind.groups[at].info.name) < bucketKey(name)) ++at;
                kind.groups.insert(kind.groups.begin() + long(at), std::move(group));
                target = &kind.groups[at];
                kind.catalogDirty = true;
            }
            if (!target->loaded) { target->rows = readRows(target->info.key); target->original = target->rows; target->loaded = true; }
            ListRow row;
            if (!makeRow(g.path, row)) continue;
            insertRow(target->rows, std::move(row));
            target->dirty = true;
        }
    }

    // Lists first, then the catalogues that name them.
    for (Kind &kind : kinds) {
        std::vector<Group> kept;
        for (Group &group : kind.groups) {
            if (group.dirty && !group.isNew && sameRows(group.original, group.rows)) group.dirty = false;   // changed and changed back
            if (group.dirty) {
                const std::string file = group.info.key + ".tsv";
                if (group.rows.empty()) {
                    if (unlink(pathOf(file).c_str()) != 0 && errno != ENOENT) return fail(file);
                    kind.catalogDirty = true;
                    changed = true;
                    continue;   // an empty group disappears, as a scan would not write it
                }
                if (!SafeFileWrite::atomicWrite(pathOf(file), rowsText(group.rows))) return fail(file);
                changed = true;
                if (group.info.count != group.rows.size()) { group.info.count = group.rows.size(); kind.catalogDirty = true; }
            }
            kept.push_back(std::move(group));
        }
        kind.groups = std::move(kept);
    }
    if (!sameRows(before, rows)) {
        if (!SafeFileWrite::atomicWrite(pathOf("Arcade.tsv"), rowsText(rows))) return fail("Arcade.tsv");
        changed = true;
    }
    for (Kind &kind : kinds) {
        if (!kind.catalogDirty) continue;
        std::string text;
        for (const Group &group : kind.groups) text += group.info.name + "\t" + std::to_string(group.info.count) + "\t" + group.info.key + "\n";
        if (!SafeFileWrite::atomicWrite(pathOf(kind.file), text)) return fail(kind.file);
        changed = true;
    }

    // The Arcade line of the catalogue: its count, or a new line when the library had no Arcade yet.
    if (!sameRows(before, rows)) {
        std::vector<std::string> lines;
        {
            std::ifstream in(pathOf(kCatalogFile));
            std::string line;
            while (std::getline(in, line)) lines.push_back(line);
        }
        bool found = false;
        for (std::string &line : lines) {
            std::vector<std::string> field = splitTabs(line);
            if (field.size() < 8 || field[0] != "Arcade") continue;
            field[5] = std::to_string(rows.size());
            line.clear();
            for (size_t i = 0; i < field.size(); ++i) line += (i ? "\t" : "") + field[i];
            found = true;
        }
        if (!found && !rows.empty()) {
            const std::string &first = rows.front().absolute.empty() ? rows.front().key : rows.front().absolute;
            const int id = resolvedRoot(first);
            if (id >= 0) {
                const bool extra = first.find("/_Arcade/") == std::string::npos;
                lines.push_back("Arcade\tArcade\tArcade\t\t0\t" + std::to_string(rows.size()) + "\t" + std::to_string(id) + "\t" + (extra ? "_Extra" : "_Arcade"));
            }
        }
        std::string text;
        for (const std::string &line : lines) text += line + "\n";
        if (!SafeFileWrite::atomicWrite(pathOf(kCatalogFile), text)) return fail(kCatalogFile);
        changed = true;
    }

    if (changedOut) *changedOut = changed;
    if (changed) load();   // the in-memory catalogue now matches the files
    return true;
}

bool GameDatabase::beginFinish() {
    DebugLog::info("finishWrite: begin, " + std::to_string(pending_.size()) + " systems");

    // Recognise each root by its largest system rather than by whichever came first
    // alphabetically. A probe pointing at a one-game folder would declare the whole drive
    // missing the day that folder goes. Cheap — O(roots × systems) — so this stays one shot.
    for (size_t i = 0; i < writing_.size(); ++i) {
        const std::string &root = writing_[i].path;
        size_t best = 0;
        for (const DatabaseSystem &system : pending_) {
            if (system.dir.compare(0, root.size(), root) != 0) continue;
            if (system.count <= best) continue;
            best = system.count;
            writing_[i].probe = system.dir.substr(root.size() + 1);
        }
    }

    {
        std::ofstream out(stagingPathOf(kRootsFile), std::ios::trunc);
        if (!out) {
            error_ = "cannot write " + stagingPathOf(kRootsFile);
            DebugLog::error(error_);
            return false;
        }
        out << kHeader << "\n";
        for (size_t i = 0; i < writing_.size(); ++i)
            out << i << "\t" << writing_[i].path << "\t" << writing_[i].probe << "\n";
    }

    catalogOut_.open(stagingPathOf(kCatalogFile), std::ios::trunc);
    if (!catalogOut_) {
        error_ = "cannot write " + stagingPathOf(kCatalogFile);
        DebugLog::error(error_);
        return false;
    }
    catalogOut_ << kHeader << "\n";
    finishPosition_ = 0;
    return true;
}

bool GameDatabase::finishStep() {
    if (finishPosition_ >= pending_.size()) return false;

    const DatabaseSystem &system = pending_[finishPosition_++];

    // Root id plus what is relative to it, the same as a game's own path (see writeSystem)
    // — not the absolute directory itself, which a drive moving to a different mount point
    // would otherwise leave permanently stale.
    const int rootId = rootIdFor(system.dir);
    const std::string relative =
        rootId >= 0 ? system.dir.substr(writing_[size_t(rootId)].path.size() + 1) : "";

    catalogOut_ << system.key << "\t" << system.name << "\t" << system.group << "\t"
                << system.core << "\t" << (system.discBased ? "1" : "0") << "\t"
                << system.count << "\t" << rootId << "\t" << relative << "\n";

    return finishPosition_ < pending_.size();
}

bool GameDatabase::finishCommit() {
    catalogOut_.close();
    DebugLog::info("finishWrite: catalogue written, committing");

    // The swap. A directory rename touches one entry, not the files inside it, so it costs
    // one sync no matter how many systems the database holds. Deleting and renaming every
    // system's file individually — the previous approach — cost one sync *per file*: on a
    // card that forces a sync on every write, that turned this step into several minutes
    // with nothing visible happening, easily read as a hang. Two renames replace all of that.
    const std::string oldGeneration = directory_ + ".old";

    // Normally nothing is here — pruneOldGenerationStep() clears it out during the *next*
    // scan's own stepping. This only fires if a rebuild follows another before that had a
    // chance to run, and it is the one place still willing to block for a while to stay
    // correct.
    if (isDirectory(oldGeneration)) removeGenerationDirectory(oldGeneration);

    if (isDirectory(directory_) && rename(directory_.c_str(), oldGeneration.c_str()) != 0) {
        error_ = "cannot move the previous database aside";
        DebugLog::error(error_);
        return false;
    }

    if (rename(stagingDirectory().c_str(), directory_.c_str()) != 0) {
        error_ = "cannot activate the new database";
        DebugLog::error(error_);
        rename(oldGeneration.c_str(), directory_.c_str());   // restore rather than go dark
        return false;
    }

    systems_ = pending_;
    pending_.clear();
    pruneChecked_ = false;   // there may be a fresh generation waiting to be cleaned up

    std::vector<Root> recorded = writing_;
    resolveRoots(recorded);


    char summary[160];
    std::snprintf(summary, sizeof(summary), "scan written: %zu systems, %zu games",
                 systems_.size(), totalGames());
    DebugLog::info(summary);
    return true;
}

bool GameDatabase::finishWrite() {
    if (!beginFinish()) return false;
    while (finishStep()) {}
    return finishCommit();
}

void GameDatabase::pruneOldGenerationStep() {
    const std::string oldGeneration = directory_ + ".old";

    if (!pruneHandle_) {
        if (pruneChecked_) return;   // already looked, there was nothing there
        pruneChecked_ = true;
        pruneHandle_ = opendir(oldGeneration.c_str());
        if (!pruneHandle_) return;
    }

    DIR *d = static_cast<DIR *>(pruneHandle_);
    dirent *entry;
    while ((entry = readdir(d)) != nullptr) {
        if (std::strcmp(entry->d_name, ".") == 0 || std::strcmp(entry->d_name, "..") == 0)
            continue;

        const std::string full = oldGeneration + "/" + entry->d_name;
        // Nothing is meant to be a directory here — see removeStragglers()'s note — but if
        // one turns up anyway, unlink() on it would just fail silently and leave this step
        // never able to finish. Worth the one synchronous exception to stay correct.
        if (isDirectory(full)) removeGenerationDirectory(full);
        else unlink(full.c_str());
        return;   // exactly one filesystem operation per call, the fallback above aside
    }

    closedir(d);
    pruneHandle_ = nullptr;
    rmdir(oldGeneration.c_str());
}

std::unique_ptr<GameDatabase> GameDatabase::open(const std::string &directory) {
    if (directory == kDirectory && storage::useSqlite())
        return std::unique_ptr<GameDatabase>(new DbGameDatabase(storage::kDatabaseFile, "/tmp/mister-pat-gamelist", true));
    return std::unique_ptr<GameDatabase>(new GameDatabase(directory));
}
