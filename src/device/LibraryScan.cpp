#include "LibraryScan.h"

#include "ArcadeGroups.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <map>
#include <set>
#include <dirent.h>
#include <sys/stat.h>

#include "DebugLog.h"
#include "Paths.h"

namespace {

bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// A disc-based system's BIOS commonly sits in region folders right next to the games —
// MegaCD/Europe, MegaCD/Japan, MegaCD/USA, each holding nothing but a cd_bios.rom — which
// otherwise look exactly like any other disc folder from the outside. Peeking inside for an
// actual disc image is what tells the two apart.
bool folderHasGame(const std::string &path, const std::vector<std::string> &extensions) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;

    bool found = false;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (SystemCatalog::looksLikeGame(name, extensions)) { found = true; break; }
    }
    closedir(d);
    return found;
}

// What a disc image or a disc folder is called once everything that only tells discs, regions and
// dumps apart is taken away: the extension, the case, tags in round or square brackets and a disc
// number ("Disc 2", "Disc2", "CD1"). "Game (USA) (Disc 1).chd", "Game (Disc 2).cue" and "GAME.chd"
// are one title; so are "disc1.cue" and "disc2.cue", which have none left at all.
std::string discTitle(std::string name, bool isFile) {
    if (isFile) {
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos && dot > 0) name.erase(dot);
    }
    for (char &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));

    for (const char *brackets : {"()", "[]"}) {
        for (size_t open = name.find(brackets[0]); open != std::string::npos; open = name.find(brackets[0], open)) {
            const size_t close = name.find(brackets[1], open);
            if (close == std::string::npos) break;
            name.replace(open, close - open + 1, " ");
        }
    }

    const auto isWord = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    for (const char *marker : {"disc", "disk", "cd"}) {
        const size_t length = std::strlen(marker);
        for (size_t at = name.find(marker); at != std::string::npos; at = name.find(marker, at + 1)) {
            if (at > 0 && isWord(name[at - 1])) continue;
            size_t digits = at + length;
            while (digits < name.size() && (name[digits] == ' ' || name[digits] == '_' || name[digits] == '-')) ++digits;
            size_t end = digits;
            while (end < name.size() && name[end] >= '0' && name[end] <= '9') ++end;
            if (end == digits || (end < name.size() && isWord(name[end]))) continue;
            name.replace(at, end - at, " ");
        }
    }

    std::string title;
    for (char c : name)
        if (isWord(c)) title.push_back(c);
    return title;
}

// What one folder directly below a disc-based system's folder adds to the game list.
//
// Normally it is one game: `path` itself when it holds the disc image, or - when someone unpacked a
// download into a folder of the same name, Game/Game/Game.cue - the single level below it. A
// multi-disc game kept as Game/Disc1/, Game/Disc2/ is `path` itself too (the discs are found below
// it when it is started), and so is a folder holding the images of one title, "Game (Disc 1).chd"
// beside "Game (Disc 2).chd". Nothing when no folder holds an image.
//
// But a folder is also where people keep many games: a share mounted at games/PSX/NAS, a folder per
// region or per letter. It is taken for that only when its names say so, by holding the images of two
// or more different titles, or two or more game folders that are not the discs of one game. Then
// each image is a game, as it is directly in the system's folder, and each folder below that holds
// an image is one. Anything less clear stays one game, as before.
//
// Only this folder and the single level below it are read, for the same reason the scan never
// recurses. `limit` is the title limit of a first-use sample, or 0.
void addDiscFolder(const CatalogEntry &system, const std::string &path, size_t limit, std::vector<std::string> &games) {
    DIR *d = opendir(path.c_str());
    if (!d) return;

    struct Other { std::string name; unsigned char type; };
    std::vector<std::string> images;   // what looks like a game here, system files included
    std::vector<Other> others;         // everything else: its folders are among these
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (SystemCatalog::looksLikeGame(name, system.extensions)) images.push_back(name);
        else others.push_back({name, entry->d_type});
    }
    closedir(d);

    // The folders are only asked for where they matter, and a file is not looked at again when the
    // directory listing already said what it is: a game's folder is mostly tracks.
    const auto folders = [&]() {
        std::vector<std::string> names;
        for (const Other &other : others) {
            if (other.type != DT_DIR && other.type != DT_UNKNOWN && other.type != DT_LNK) continue;
            if (SystemCatalog::isIgnoredDirectory(other.name)) continue;
            if (other.type == DT_DIR || isDirectory(path + "/" + other.name)) names.push_back(other.name);
        }
        return names;
    };
    const auto full = [&]() { return limit && games.size() >= limit; };

    if (!images.empty()) {
        // A zip says nothing about discs, and a BIOS dump is no title.
        std::set<std::string> titles;
        for (const std::string &name : images) {
            const size_t dot = name.find_last_of('.');
            if (strcasecmp(name.c_str() + dot, ".zip") == 0 || SystemCatalog::isSystemFile(system.key, name)) continue;
            titles.insert(discTitle(name, true));
        }
        if (titles.size() < 2) { games.push_back(path); return; }

        for (const std::string &name : images) {
            if (full()) return;
            if (!SystemCatalog::isSystemFile(system.key, name)) games.push_back(path + "/" + name);
        }
        for (const std::string &name : folders()) {
            if (full()) return;
            if (SystemCatalog::isSystemFile(system.key, name)) continue;
            if (folderHasGame(path + "/" + name, system.extensions)) games.push_back(path + "/" + name);
        }
        return;
    }

    std::vector<std::string> found;
    std::set<std::string> titles;
    for (const std::string &name : folders()) {
        if (!folderHasGame(path + "/" + name, system.extensions)) continue;
        found.push_back(path + "/" + name);
        titles.insert(discTitle(name, false));
    }
    if (found.empty()) return;
    if (found.size() == 1 || titles.size() < 2) { games.push_back(found.size() == 1 ? found.front() : path); return; }
    for (const std::string &folder : found) {
        if (full()) return;
        games.push_back(folder);
    }
}

} // namespace

namespace {
long long nowMs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<long long>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

std::string lowerCase(std::string text) {
    for (char &ch : text) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}
}  // namespace

void LibraryScan::start(const std::vector<std::string> &roots, const std::vector<std::string> &systemKeys) {
    startWithLimits(roots, 0, 0, systemKeys);
}

void LibraryScan::startJumpStart(const std::vector<std::string> &roots,
                                 size_t maxTitlesPerSystem, size_t maxArcadeTitles) {
    startWithLimits(roots, maxTitlesPerSystem, maxArcadeTitles);
}

void LibraryScan::startWithLimits(const std::vector<std::string> &roots,
                                 size_t maxTitlesPerSystem, size_t maxArcadeTitles,
                                 const std::vector<std::string> &systemKeys) {
    roots_ = roots.empty() ? detectRoots() : roots;
    onlyKeys_.clear();
    for (const std::string &key : systemKeys) onlyKeys_.push_back(lowerCase(key));
    carry_.clear();
    carryPosition_ = 0;
    carryArcadeGroups_ = false;
    scanStartedMs_ = phaseStartedMs_ = nowMs();
    maxTitlesPerSystem_ = maxTitlesPerSystem;
    maxArcadeTitles_ = maxArcadeTitles;
    queue_.clear();
    progressItems_.clear();
    position_ = written_ = games_ = 0;
    current_.clear();
    error_.clear();
    writeStarted_ = false;
    arcadeStarted_ = false;
    arcadeKept_ = 0;
    arcadePrepared_ = false;
    hasArcade_ = false;
    arcadeLists_.clear();
    arcadeListsDone_ = 0;
    manufacturers_.clear();
    categories_.clear();
    state_ = State::Discovering;
}

void LibraryScan::cancel() {
    if (running()) {
        error_ = "Scan cancelled. The game list was not replaced.";
        state_ = State::Failed;
    }
}

float LibraryScan::progress() const {
    if (state_ == State::Done) return 1.0f;
    if (state_ == State::Writing) {
        const size_t total = database_.finishTotal();
        return total ? float(database_.finishDone()) / float(total) : 1.0f;
    }
    if (position_ >= queue_.size() && arcadeStarted_) return arcade_.progress();
    if (queue_.empty()) return 0.0f;
    return float(position_) / float(queue_.size());
}

std::string LibraryScan::statusLine() const {
    char buffer[160];

    switch (state_) {
    case State::Idle:
        return "Waiting to scan";
    case State::Discovering:
        return "Looking for game folders on " + std::to_string(roots_.size()) + " drives…";
    case State::Scanning:
        if (position_ >= queue_.size()) {
            if (arcadePrepared_) {
                std::snprintf(buffer, sizeof(buffer),
                              "Arcade: %zu games ready  ·  saving lists %zu of %zu",
                              arcadeKept_, std::min(arcadeListsDone_, arcadeLists_.size()),
                              arcadeLists_.size());
                return buffer;
            }
            return "Arcade  ·  " + arcade_.statusLine();
        }
        std::snprintf(buffer, sizeof(buffer), "System %zu of %zu: %s  ·  %zu games found",
                      position_ + 1, queue_.size(), current_.c_str(), games_);
        return buffer;
    case State::Writing:
        std::snprintf(buffer, sizeof(buffer), "Saving game lists: %zu of %zu",
                      database_.finishDone(), database_.finishTotal());
        return buffer;
    case State::Done:
        std::snprintf(buffer, sizeof(buffer), "%zu systems and %zu games added to the saved list",
                      written_, games_);
        return buffer;
    case State::Failed:
    default:
        return error_.empty() ? "The game scan could not finish" : error_;
    }
}

std::vector<std::string> LibraryScan::scanOne(const CatalogEntry &system) const {
    std::vector<std::string> games;
    std::vector<std::string> subdirectories;

    DIR *d = opendir(system.dir.c_str());
    if (!d) return games;

    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (SystemCatalog::isSystemFile(system.key, name)) continue;

        const std::string full = system.dir + "/" + name;

        if (isDirectory(full)) {
            if (SystemCatalog::isIgnoredDirectory(name)) continue;

            // A CD game is a folder of tracks, so the folder is the game — but only if it
            // actually holds one; a BIOS folder (MegaCD/Europe, /Japan, /USA, each holding
            // nothing but cd_bios.rom) looks exactly like one from the outside otherwise.
            // And a folder that holds many of them is listed game by game (see addDiscFolder).
            // For everything else a folder is just how someone chose to organise their ROMs.
            if (system.discBased) {
                addDiscFolder(system, full, maxTitlesPerSystem_, games);
            } else {
                subdirectories.push_back(full);
            }
            if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) break;
            continue;
        }

        if (SystemCatalog::looksLikeGame(name, system.extensions)) games.push_back(full);
        if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) break;
    }
    closedir(d);
    if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) {
        std::sort(games.begin(), games.end(), [](const std::string &a, const std::string &b) {
            const size_t sa = a.find_last_of('/'), sb = b.find_last_of('/');
            return strcasecmp(a.c_str() + (sa == std::string::npos ? 0 : sa + 1),
                              b.c_str() + (sb == std::string::npos ? 0 : sb + 1)) < 0;
        });
        return games;
    }

    // One level down, and no further. Libraries are sometimes sorted into A/B/C folders;
    // they are never nested deeply, and unbounded recursion on a large drive is exactly the
    // access pattern to avoid.
    for (const std::string &sub : subdirectories) {
        DIR *inner = opendir(sub.c_str());
        if (!inner) continue;

        while (dirent *entry = readdir(inner)) {
            const std::string name = entry->d_name;
            if (name.empty() || name[0] == '.') continue;

            const std::string full = sub + "/" + name;
            if (isDirectory(full)) continue;
            if (SystemCatalog::looksLikeGame(name, system.extensions) &&
                !SystemCatalog::isSystemFile(system.key, name)) games.push_back(full);
            if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) break;
        }
        closedir(inner);
        if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) break;
    }

    std::sort(games.begin(), games.end(), [](const std::string &a, const std::string &b) {
        const size_t sa = a.find_last_of('/'), sb = b.find_last_of('/');
        return strcasecmp(a.c_str() + (sa == std::string::npos ? 0 : sa + 1),
                          b.c_str() + (sb == std::string::npos ? 0 : sb + 1)) < 0;
    });
    if (maxTitlesPerSystem_ && games.size() > maxTitlesPerSystem_)
        games.resize(maxTitlesPerSystem_);

    return games;
}

namespace {

using arcadegroups::bucketKey;
using arcadegroups::groupKey;
using arcadegroups::nameLess;

// Games of one manufacturer or category. MRA authors spell the same thing differently —
// "Beat 'Em Up" and "Beat 'em Up" — and two tiles for one category is worse than either
// spelling, so names are grouped without regard to case or stray spaces, and shown under
// whichever spelling was met first.
struct Bucket {
    std::string name;
    std::vector<std::string> paths;
};
using Buckets = std::map<std::string, Bucket>;

void addToBucket(Buckets &buckets, const std::string &name, const std::string &path) {
    Bucket &bucket = buckets[bucketKey(name)];
    if (bucket.name.empty()) bucket.name = name;
    bucket.paths.push_back(path);
}

void buildGroups(const char *prefix, const Buckets &by, std::vector<DatabaseGroup> &groups,
                 std::vector<std::pair<std::string, std::vector<std::string>>> &lists) {
    std::set<std::string> used;
    for (const auto &entry : by) {
        DatabaseGroup group;
        group.name = entry.second.name;
        group.count = entry.second.paths.size();
        group.key = groupKey(prefix, group.name, used);
        groups.push_back(group);
        lists.push_back({group.key, entry.second.paths});
    }
}

} // namespace

bool LibraryScan::prepareArcade() {
    arcadePrepared_ = true;

    // Only what can actually start, judged by the same core / ROM zip / CRC check the
    // Arcade Games table shows — the library lists what works, the table explains the rest.
    // The same game can sit on both the card and a drive, because people keep a full copy on
    // each; it is listed once, since a .mra is found by its path below _Arcade and MiSTer
    // searches the ROM zips on every volume regardless.
    std::set<std::string> seen;
    std::vector<const ArcadeEntry *> kept;
    for (const ArcadeEntry &entry : arcade_.entries()) {
        if (!entry.mightWork()) continue;

        // the same game on two volumes is one game; the same file name in two different folders (_Arcade and _Extra) is two
        const std::string arcadeRoot = MraFile::arcadeRootOf(entry.mraPath);
        const size_t volumeEnd = arcadeRoot.empty() ? std::string::npos : arcadeRoot.rfind("/_");
        const std::string relative =
            volumeEnd == std::string::npos ? entry.mraPath : entry.mraPath.substr(volumeEnd + 1);
        if (seen.insert(relative).second) kept.push_back(&entry);
    }
    if (kept.empty()) return true;

    std::sort(kept.begin(), kept.end(), [](const ArcadeEntry *a, const ArcadeEntry *b) {
        return nameLess(a->mraPath, b->mraPath);
    });
    if (maxArcadeTitles_ && kept.size() > maxArcadeTitles_)
        kept.resize(maxArcadeTitles_);

    // A game with no manufacturer or category is still a game. Dropping it from those two
    // views would make it findable in one place only, without saying so.
    std::vector<std::string> all;
    Buckets byManufacturer, byCategory;
    for (const ArcadeEntry *entry : kept) {
        all.push_back(entry->mraPath);
        addToBucket(byManufacturer, entry->manufacturer.empty() ? "(Unknown)" : entry->manufacturer,
                    entry->mraPath);
        addToBucket(byCategory, entry->category.empty() ? "(Uncategorized)" : entry->category,
                    entry->mraPath);
    }

    // The catalogue records one directory per system. For Arcade that is only a probe for
    // recognising the volume again — the games themselves carry their own root each.
    std::string home;
    for (const std::string &root : roots_) {
        if (isDirectory(root + "/_Arcade")) { home = root + "/_Arcade"; break; }
    }
    if (home.empty())
        for (const std::string &root : roots_)
            if (isDirectory(root + "/_Extra")) { home = root + "/_Extra"; break; }

    DatabaseSystem record;
    record.key = "Arcade";
    record.name = "Arcade";
    record.group = "Arcade";
    record.dir = home;

    if (!database_.writeSystem(record, all)) {
        fail(database_.lastError());
        return false;
    }

    std::vector<std::pair<std::string, std::vector<std::string>>> lists;
    buildGroups("Arcade-Manufacturer-", byManufacturer, manufacturers_, lists);
    buildGroups("Arcade-Category-", byCategory, categories_, lists);
    for (auto &list : lists) arcadeLists_.push_back({list.first, std::move(list.second)});

    arcadeKept_ = all.size();
    ++written_;
    games_ += all.size();
    return true;
}

bool LibraryScan::writeArcadeStep() {
    if (arcadeListsDone_ < arcadeLists_.size()) {
        const ArcadeList &list = arcadeLists_[arcadeListsDone_++];
        if (!database_.writeGroupList(list.key, list.paths)) fail(database_.lastError());
        return true;
    }

    // The two catalogues go last, so a scan that stops part-way never leaves one naming
    // a list that was not written.
    if (arcadeListsDone_ == arcadeLists_.size()) {
        ++arcadeListsDone_;
        if (!manufacturers_.empty() &&
            (!database_.writeGroupCatalog(GameDatabase::kArcadeManufacturers, manufacturers_) ||
             !database_.writeGroupCatalog(GameDatabase::kArcadeCategories, categories_)))
            fail(database_.lastError());
        return true;
    }
    return false;
}

// A partial scan keeps the systems it does not rebuild: each saved list is read and written into the new database, one per step. When Arcade is not
// among the rebuilt systems its manufacturer and category lists and the two catalogues over them go the same way (as one step).
bool LibraryScan::carryOverStep() {
    if (carryPosition_ < carry_.size()) {
        const DatabaseSystem &saved = carry_[carryPosition_++];
        const std::vector<std::string> paths = database_.pathsFor(saved.key);
        if (!paths.empty() && !database_.writeSystem(saved, paths)) fail(database_.lastError());
        return true;
    }
    if (carryArcadeGroups_) {
        carryArcadeGroups_ = false;
        for (const char *file : {GameDatabase::kArcadeManufacturers, GameDatabase::kArcadeCategories}) {
            const std::vector<DatabaseGroup> groups = database_.groupsFor(file);
            if (groups.empty()) continue;
            for (const DatabaseGroup &group : groups) {
                if (!database_.writeGroupList(group.key, database_.pathsFor(group.key))) { fail(database_.lastError()); return true; }
            }
            if (!database_.writeGroupCatalog(file, groups)) fail(database_.lastError());
        }
        return true;
    }
    return false;
}

void LibraryScan::fail(std::string message) {
    error_ = std::move(message);
    DebugLog::warn("scan: " + error_);
    state_ = State::Failed;
}

void LibraryScan::step() {
    switch (state_) {
    case State::Discovering: {
        if (roots_.empty()) {
            fail("No connected drives were found. Connect a drive with your games and try again.");
            return;
        }

        // Arcade has no game directory next to a core to be found by the discovery below —
        // its games are the .mra files under _Arcade, and its cores sit in _Arcade/cores,
        // which the core index does not list — so a machine holding only those is still
        // worth scanning.
        bool hasArcade = false;
        for (const std::string &root : roots_)
            for (const std::string &folder : MraFile::arcadeFolders())
                if (isDirectory(root + "/" + folder)) hasArcade = true;
        hasArcade_ = hasArcade;

        cores_.scan(roots_);
        if (cores_.empty() && !hasArcade) {
            fail("No MiSTer cores were found on the connected drives. Connect the MiSTer SD card and try again.");
            return;
        }

        queue_ = SystemCatalog::discover(roots_, cores_);
        if (queue_.empty() && !hasArcade) {
            fail("No supported game folders were found. Check that your games are in the folders used by the installed systems.");
            return;
        }

        std::vector<std::string> writeRoots = roots_;
        if (partial()) {
            // Only the chosen systems are read; the rest of the saved game list stays as it is and is copied across below.
            if (!database_.load() || database_.empty()) {
                fail("There is no saved game list to update yet. Scan all systems first.");
                return;
            }
            if (!database_.missingRoots().empty()) {
                fail("A drive of your saved game list is not connected. Connect it, or scan all systems.");
                return;
            }
            std::vector<CatalogEntry> chosen;
            for (const CatalogEntry &entry : queue_)
                if (std::find(onlyKeys_.begin(), onlyKeys_.end(), lowerCase(entry.key)) != onlyKeys_.end()) chosen.push_back(entry);
            queue_ = std::move(chosen);
            hasArcade_ = hasArcade && std::find(onlyKeys_.begin(), onlyKeys_.end(), "arcade") != onlyKeys_.end();
            for (const DatabaseSystem &saved : database_.systems())
                if (std::find(onlyKeys_.begin(), onlyKeys_.end(), lowerCase(saved.key)) == onlyKeys_.end()) carry_.push_back(saved);
            carryArcadeGroups_ = std::find(onlyKeys_.begin(), onlyKeys_.end(), "arcade") == onlyKeys_.end();
            for (const std::string &root : detectRoots())   // the saved lists of the other systems may name any connected drive
                if (std::find(writeRoots.begin(), writeRoots.end(), root) == writeRoots.end()) writeRoots.push_back(root);
        }

        if (!database_.beginWrite(writeRoots)) {
            fail(database_.lastError());
            return;
        }

        progressItems_.reserve(queue_.size() + (hasArcade_ ? 1 : 0));
        for (const CatalogEntry &entry : queue_)
            progressItems_.push_back({entry.name, "Waiting", false, false});
        if (hasArcade_) progressItems_.push_back({"Arcade", "Waiting", false, false});

        std::printf("scan: %zu candidate systems on %zu volumes\n", queue_.size(),
                    roots_.size());
        {
            char line[200];
            std::snprintf(line, sizeof(line), "scan: looked for game folders on %zu drives in %lld ms: %zu systems%s, %zu carried over",
                          roots_.size(), nowMs() - phaseStartedMs_, queue_.size(), partial() ? " (only the chosen ones)" : "", carry_.size());
            DebugLog::info(line);
            phaseStartedMs_ = nowMs();
        }
        state_ = State::Scanning;
        return;
    }

    case State::Scanning: {
        // Piggybacks on a phase that already takes a while and already moves one step per
        // frame, so a few extra filesystem operations here are the last place anyone notices
        // them. This is what clears out whatever the *previous* rebuild's finishWrite() swap
        // left behind — see GameDatabase::pruneOldGenerationStep().
        database_.pruneOldGenerationStep();

        if (carryOverStep()) return;   // a partial scan: the saved lists of the systems that are not rebuilt, one per step

        if (position_ >= queue_.size()) {
            if (!arcadeStarted_) {
                arcadeStarted_ = true;
                if (hasArcade_) {
                    phaseStartedMs_ = nowMs();
                    struct stat patRoot {};
                    arcade_.setCachePath(stat(MISTER_PAT_ROOT, &patRoot) == 0 && S_ISDIR(patRoot.st_mode) ? MISTER_PAT_ROOT "/arcade-check.tsv" : "");
                    arcade_.start(roots_, romSearchOrder_, maxArcadeTitles_);
                    current_ = "Arcade";
                    if (!progressItems_.empty()) {
                        progressItems_.back().active = true;
                        progressItems_.back().status = "Checking working games…";
                    }
                } else {
                    arcadePrepared_ = true;
                }
                return;
            }
            if (arcade_.running()) {
                arcade_.step();
                return;
            }
            if (!arcadePrepared_) {
                prepareArcade();
                if (hasArcade_) {
                    char line[160];
                    std::snprintf(line, sizeof(line), "scan: Arcade check in %lld ms: %zu working games (%zu games read again, %zu from the saved check)",
                                  nowMs() - phaseStartedMs_, arcadeKept_, arcade_.cacheMisses(), arcade_.cacheHits());
                    DebugLog::info(line);
                }
                if (hasArcade_ && !progressItems_.empty()) {
                    ProgressItem &item = progressItems_.back();
                    item.active = false;
                    item.done = true;
                    item.status = arcadeKept_ ? std::to_string(arcadeKept_) + " titles ready"
                                              : "No working titles found";
                }
                return;
            }
            if (writeArcadeStep()) return;
            state_ = State::Writing;
            return;
        }

        const CatalogEntry &system = queue_[position_];
        current_ = system.name;
        if (position_ < progressItems_.size()) {
            progressItems_[position_].active = true;
            progressItems_[position_].status = "Reading titles…";
        }

        const long long systemStarted = nowMs();
        const std::vector<std::string> games = scanOne(system);
        {
            char line[200];
            std::snprintf(line, sizeof(line), "scan: %s: %zu games in %lld ms", system.name.c_str(), games.size(), nowMs() - systemStarted);
            DebugLog::info(line);
        }
        if (position_ < progressItems_.size()) {
            ProgressItem &item = progressItems_[position_];
            item.active = false;
            item.done = true;
            item.status = games.empty() ? "No titles found"
                                        : std::to_string(games.size()) + " titles ready";
        }
        if (!games.empty()) {
            DatabaseSystem record;
            record.key = system.key;
            record.name = system.name;
            record.group = system.group;
            record.core = system.core;
            record.dir = system.dir;
            record.discBased = system.discBased;

            if (!database_.writeSystem(record, games)) {
                fail(database_.lastError());
                return;
            }

            ++written_;
            games_ += games.size();
        }

        ++position_;
        return;
    }

    case State::Writing: {
        if (!writeStarted_) {
            writeStarted_ = true;
            phaseStartedMs_ = nowMs();
            if (!database_.beginFinish()) {
                fail(database_.lastError());
                return;
            }
            // Nothing to write a catalogue line for — go straight to committing rather
            // than waiting for a finishStep() call that would never have anything to do.
            if (database_.finishTotal() > 0) return;
        } else if (database_.finishStep()) {
            return;   // one more line written this call; more still to go
        }

        if (!database_.finishCommit()) {
            fail(database_.lastError());
            return;
        }
        {
            char line[200];
            std::snprintf(line, sizeof(line), "scan: saved the game lists in %lld ms; the scan took %lld ms in all", nowMs() - phaseStartedMs_, nowMs() - scanStartedMs_);
            DebugLog::info(line);
        }
        state_ = State::Done;
        return;
    }

    default:
        return;
    }
}
