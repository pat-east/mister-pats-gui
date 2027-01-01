#include "LibraryScan.h"
#include "GameFolders.h"

#include "ArcadeGroups.h"
#include "Archive.h"
#include "GameNames.h"

#include <cerrno>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <map>
#include <set>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#include "DebugLog.h"
#include "db/Cache.h"
#include "DiscFolders.h"
#include "Paths.h"

namespace {

bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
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

void LibraryScan::start(const std::vector<std::string> &roots, const std::vector<std::string> &systemKeys, unsigned depth) {
    startWithLimits(roots, 0, 0, systemKeys, depth);
}

void LibraryScan::startJumpStart(const std::vector<std::string> &roots,
                                 size_t maxTitlesPerSystem, size_t maxArcadeTitles) {
    startWithLimits(roots, maxTitlesPerSystem, maxArcadeTitles);
}

void LibraryScan::startWithLimits(const std::vector<std::string> &roots,
                                 size_t maxTitlesPerSystem, size_t maxArcadeTitles,
                                 const std::vector<std::string> &systemKeys, unsigned depth) {
    if (open_) {
        databaseOwner_ = open_();
        database_ = databaseOwner_.get();
    }
    depth_ = depth < 1 ? 1 : depth;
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
    identify_.clear();
    identified_ = 0;
    ids_.reset(new romid::Cache);
    romIds_.clear();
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
        const size_t total = database_->finishTotal();
        return total ? float(database_->finishDone()) / float(total) : 1.0f;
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
                      database_->finishDone(), database_->finishTotal());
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

namespace {

// DOS games come as launchers, not as files in the system's folder: a game of the MiSTer DOS collections (https://0mhz.net) is a .mgl in
// "_DOS Games" that names the ao486 core and its own hard disk image (games/ao486/media/<game>/<game>.vhd). Every .mgl of a "_DOS Games"
// folder on any drive whose <rbf> is the ao486 core is a game of the PC (486) system; it is started as it is, MiSTer reads the rest from it.
bool namesAo486Core(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream text;
    text << in.rdbuf();
    std::string content = text.str();
    if (content.size() > 16384) content.resize(16384);
    for (char &c : content) c = char(std::tolower((unsigned char)c));
    const size_t open = content.find("<rbf>");
    const size_t close = content.find("</rbf>");
    if (open == std::string::npos || close == std::string::npos || close < open) return false;
    return content.substr(open + 5, close - open - 5).find("ao486") != std::string::npos;
}

std::vector<std::string> dosLaunchers(const std::vector<std::string> &roots) {
    std::vector<std::string> found;
    for (const std::string &root : roots) {
        const std::string folder = root + "/_DOS Games";
        DIR *d = opendir(folder.c_str());
        if (!d) continue;
        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.size() < 5 || name[0] == '.' || strcasecmp(name.c_str() + name.size() - 4, ".mgl") != 0) continue;
            const std::string full = folder + "/" + name;
            if (namesAo486Core(full)) found.push_back(full);
        }
        closedir(d);
    }
    return found;
}

// The name of a game inside an archive without its folder, extension, tags and a trailing disk number.
std::string diskTitle(const std::string &entry) {
    std::string name = entry.substr(entry.find_last_of('/') + 1);
    name = name.substr(0, name.find_last_of('.'));
    std::vector<std::string> labels;
    std::string title = gamenames::versionKey(gamenames::versionTitle(name, &labels));
    while (!title.empty() && (std::isdigit(static_cast<unsigned char>(title.back())) || title.back() == ' ')) title.pop_back();
    return title;
}

// A zip that holds several ROMs is not a game: each ROM in it is, listed as "<zip>/<name in the zip>". One with a single ROM stays the
// zip, and so does one that holds the disks of one game.
std::vector<std::string> unpacked(const CatalogEntry &system, std::vector<std::string> games) {
    if (system.extensions.empty()) return games;   // nothing says what in the zip is a ROM
    std::vector<std::string> out;
    out.reserve(games.size());
    for (std::string &game : games) {
        if (game.size() < 4 || strcasecmp(game.c_str() + game.size() - 4, ".zip") != 0) { out.push_back(std::move(game)); continue; }
        std::vector<std::string> roms;
        for (const ArchiveEntry &entry : Archive::roms(game, system.extensions))
            if (entry.name.find_first_of("\t\r\n") == std::string::npos && !SystemCatalog::isSystemFile(system.key, entry.name)) roms.push_back(entry.name);
        const bool disks = roms.size() > 1 && std::all_of(roms.begin(), roms.end(), [&](const std::string &name) {
            return gamenames::isDiskImage(name) && diskTitle(name) == diskTitle(roms.front());
        });
        if (roms.size() < 2 || disks) { out.push_back(std::move(game)); continue; }
        for (const std::string &name : roms) out.push_back(game + "/" + name);
    }
    return out;
}

}  // namespace

std::vector<std::string> LibraryScan::scanOne(const CatalogEntry &system) const {
    std::vector<std::string> games;
    std::vector<std::string> subdirectories;
    if (strcasecmp(system.key.c_str(), "AO486") == 0) games = dosLaunchers(roots_);

    DIR *d = opendir(system.dir.c_str());
    if (!d) return games;

    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (SystemCatalog::isSystemFile(system.key, name)) continue;

        const std::string full = system.dir + "/" + name;

        if (isDirectory(full)) {
            if (SystemCatalog::isIgnoredDirectory(name)) continue;

            // A CD game is a folder of tracks, so the folder is the game, but only if it
            // actually holds one: a BIOS folder (MegaCD/Europe, /Japan, /USA, each holding
            // nothing but cd_bios.rom) looks exactly like one from the outside otherwise. A folder
            // that only sorts games (PSX/NTSC/, PSX/PAL/) is not a game; the games in it are.
            // See DiscFolders.h. For everything else a folder is just how someone chose to
            // organise their ROMs.
            if (system.discBased) {
                discfolders::Rules rules;
                rules.isImage = [&system](const std::string &file) {
                    return SystemCatalog::looksLikeGame(file, system.extensions) &&
                           !SystemCatalog::isSystemFile(system.key, file);
                };
                rules.isIgnoredDir = [](const std::string &folder) {
                    return SystemCatalog::isIgnoredDirectory(folder);
                };
                for (const std::string &game : discfolders::gamesIn(full, rules, depth_)) games.push_back(game);
                if (maxTitlesPerSystem_ && games.size() > maxTitlesPerSystem_) games.resize(maxTitlesPerSystem_);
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

    // Further down, as many folder levels as the scan was started with (1: the folders directly in the system's folder, as always). The walk
    // happens only here, in a scan, never while browsing; a deeper walk reads more of the drive, which is why the user chooses it.
    std::vector<std::pair<std::string, unsigned>> pending;
    for (const std::string &sub : subdirectories) pending.push_back({sub, 1});
    while (!pending.empty() && !(maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_)) {
        const std::pair<std::string, unsigned> current = pending.back();
        pending.pop_back();
        DIR *inner = opendir(current.first.c_str());
        if (!inner) continue;

        while (dirent *entry = readdir(inner)) {
            const std::string name = entry->d_name;
            if (name.empty() || name[0] == '.') continue;

            const std::string full = current.first + "/" + name;
            if (isDirectory(full)) {
                if (current.second < depth_ && !SystemCatalog::isIgnoredDirectory(name)) pending.push_back({full, current.second + 1});
                continue;
            }
            if (SystemCatalog::looksLikeGame(name, system.extensions) &&
                !SystemCatalog::isSystemFile(system.key, name)) games.push_back(full);
            if (maxTitlesPerSystem_ && games.size() >= maxTitlesPerSystem_) break;
        }
        closedir(inner);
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

bool LibraryScan::clearArcadeCache() { return ArcadeCheckCache::clear(); }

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
        if (!arcadeSkipped_ && !entry.mightWork()) continue;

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

    if (!database_->writeSystem(record, all)) {
        fail(database_->lastError());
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
        if (!database_->writeGroupList(list.key, list.paths)) fail(database_->lastError());
        return true;
    }

    // The two catalogues go last, so a scan that stops part-way never leaves one naming
    // a list that was not written.
    if (arcadeListsDone_ == arcadeLists_.size()) {
        ++arcadeListsDone_;
        if (!manufacturers_.empty() &&
            (!database_->writeGroupCatalog(GameDatabase::kArcadeManufacturers, manufacturers_) ||
             !database_->writeGroupCatalog(GameDatabase::kArcadeCategories, categories_)))
            fail(database_->lastError());
        return true;
    }
    return false;
}

// A partial scan keeps the systems it does not rebuild: each saved list is read and written into the new database, one per step. When Arcade is not
// among the rebuilt systems its manufacturer and category lists and the two catalogues over them go the same way (as one step).
bool LibraryScan::carryOverStep() {
    if (carryPosition_ < carry_.size()) {
        const DatabaseSystem &saved = carry_[carryPosition_++];
        const std::vector<std::string> paths = database_->pathsFor(saved.key);
        if (!paths.empty() && !database_->writeSystem(saved, paths)) fail(database_->lastError());
        database_->savedRomIds(saved.key, romIds_);
        return true;
    }
    if (carryArcadeGroups_) {
        carryArcadeGroups_ = false;
        for (const char *file : {GameDatabase::kArcadeManufacturers, GameDatabase::kArcadeCategories}) {
            const std::vector<DatabaseGroup> groups = database_->groupsFor(file);
            if (groups.empty()) continue;
            for (const DatabaseGroup &group : groups) {
                if (!database_->writeGroupList(group.key, database_->pathsFor(group.key))) { fail(database_->lastError()); return true; }
            }
            if (!database_->writeGroupCatalog(file, groups)) fail(database_->lastError());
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

// The current system is listed and read: on to the next.
void LibraryScan::finishSystem(size_t titles) {
    if (position_ < progressItems_.size()) {
        ProgressItem &item = progressItems_[position_];
        item.active = false;
        item.done = true;
        item.status = titles ? std::to_string(titles) + " titles ready" : "No titles found";
    }
    identify_.clear();
    identified_ = 0;
    if (ids_) ids_->save();
    ++position_;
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

        // Game folders (Settings): cores and Arcade come from every connected drive, games only from the chosen ones and the added folders.
        const gamefolders::Config folders = gamefolders::current();
        for (const std::string &folder : folders.custom)
            if (!gamefolders::contains(folders.off, folder) && !gamefolders::reachable(folder)) {
                fail("The game folder " + folder + " is not reachable. Connect it, or switch it off under Game folders.");
                return;
            }
        rivals_.clear();
        queue_ = SystemCatalog::discover(gamefolders::gameRoots(roots_, folders), cores_, &rivals_);
        if (queue_.empty() && !hasArcade) {
            fail("No supported game folders were found. Check that your games are in the folders used by the installed systems.");
            return;
        }

        std::vector<std::string> writeRoots = roots_;
        for (const std::string &folder : folders.custom)
            if (!gamefolders::contains(writeRoots, folder)) writeRoots.push_back(folder);
        if (partial()) {
            // Only the chosen systems are read; the rest of the saved game list stays as it is and is copied across below.
            if (!database_->load() || database_->empty()) {
                fail("There is no saved game list to update yet. Scan all systems first.");
                return;
            }
            if (!database_->missingRoots().empty()) {
                fail("A drive of your saved game list is not connected. Connect it, or scan all systems.");
                return;
            }
            std::vector<CatalogEntry> chosen;
            for (const CatalogEntry &entry : queue_)
                if (std::find(onlyKeys_.begin(), onlyKeys_.end(), lowerCase(entry.key)) != onlyKeys_.end()) chosen.push_back(entry);
            queue_ = std::move(chosen);
            hasArcade_ = hasArcade && std::find(onlyKeys_.begin(), onlyKeys_.end(), "arcade") != onlyKeys_.end();
            for (const DatabaseSystem &saved : database_->systems())
                if (std::find(onlyKeys_.begin(), onlyKeys_.end(), lowerCase(saved.key)) == onlyKeys_.end()) carry_.push_back(saved);
            carryArcadeGroups_ = std::find(onlyKeys_.begin(), onlyKeys_.end(), "arcade") == onlyKeys_.end();
            for (const std::string &root : detectRoots())   // the saved lists of the other systems may name any connected drive
                if (std::find(writeRoots.begin(), writeRoots.end(), root) == writeRoots.end()) writeRoots.push_back(root);
            for (const std::string &root : database_->roots())
                if (!root.empty() && !gamefolders::contains(writeRoots, root)) writeRoots.push_back(root);
        }

        if (!database_->beginWrite(writeRoots)) {
            fail(database_->lastError());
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
        database_->pruneOldGenerationStep();

        if (carryOverStep()) return;   // a partial scan: the saved lists of the systems that are not rebuilt, one per step

        if (position_ >= queue_.size()) {
            if (!arcadeStarted_) {
                arcadeStarted_ = true;
                if (hasArcade_) {
                    phaseStartedMs_ = nowMs();
                    arcade_.setCaching(true);
                    arcadeSkipped_ = skipArcadeVerification && skipArcadeVerification();
                    arcade_.setSkipVerification(arcadeSkipped_);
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

        // The system just listed: read what each of its ROMs is, a little per step, so the screen stays alive.
        if (identified_ < identify_.size()) {
            const long long until = nowMs() + 80;
            const std::vector<std::string> &extensions = queue_[position_].extensions;
            do {
                const std::string &file = identify_[identified_++];
                romIds_[file] = ids_->of(file, extensions);
            } while (identified_ < identify_.size() && nowMs() < until);
            if (position_ < progressItems_.size())
                progressItems_[position_].status = "Identifying " + std::to_string(identified_) + " of " + std::to_string(identify_.size());
            if (identified_ < identify_.size()) return;
            finishSystem(identify_.size());
            return;
        }

        CatalogEntry system = queue_[position_];
        current_ = system.name;
        if (position_ < progressItems_.size()) {
            progressItems_[position_].active = true;
            progressItems_[position_].status = "Reading titles…";
        }

        const long long systemStarted = nowMs();
        std::vector<std::string> games = scanOne(system);
        // A system found in two folders: the one with more games is the library, whatever else the
        // other one holds. Reading the second one costs little, since it is nearly always a stub.
        const bool merge = gamefolders::current().merge;
        for (const CatalogEntry &rival : rivals_) {
            if (CoreIndex::normalise(rival.key) != CoreIndex::normalise(system.key)) continue;
            std::vector<std::string> other = scanOne(rival);
            if (merge) {
                for (std::string &game : other)
                    if (!gamefolders::contains(games, game)) games.push_back(std::move(game));
                std::stable_sort(games.begin(), games.end(), [](const std::string &a, const std::string &b) {
                    return strcasecmp(a.c_str() + a.find_last_of('/') + 1, b.c_str() + b.find_last_of('/') + 1) < 0;
                });
                continue;
            }
            if (other.size() <= games.size()) continue;
            DebugLog::info("scan: " + system.name + ": " + rival.dir + " holds more games than " + system.dir + ", reading that one");
            games = std::move(other);
            system.core = rival.core;
            system.group = rival.group;
            system.root = rival.root;
            system.dir = rival.dir;
        }
        {
            char line[200];
            std::snprintf(line, sizeof(line), "scan: %s: %zu games in %lld ms", system.name.c_str(), games.size(), nowMs() - systemStarted);
            DebugLog::info(line);
        }
        games = unpacked(system, std::move(games));
        if (!games.empty()) {
            DatabaseSystem record;
            record.key = system.key;
            record.name = system.name;
            record.group = system.group;
            record.core = system.core;
            record.dir = system.dir;
            record.discBased = system.discBased;

            if (!database_->writeSystem(record, games)) {
                fail(database_->lastError());
                return;
            }

            ++written_;
            games_ += games.size();
        }

        identify_ = database_->needsRomIds() ? games : std::vector<std::string>();   // only the database asks what a file is
        identified_ = 0;
        if (identify_.empty()) finishSystem(games.size());
        return;
    }

    case State::Writing: {
        if (!writeStarted_) {
            writeStarted_ = true;
            phaseStartedMs_ = nowMs();
            if (!database_->beginFinish()) {
                fail(database_->lastError());
                return;
            }
            // Nothing to write a catalogue line for — go straight to committing rather
            // than waiting for a finishStep() call that would never have anything to do.
            if (database_->finishTotal() > 0) return;
        } else if (database_->finishStep()) {
            return;   // one more line written this call; more still to go
        }

        database_->knowRomIds(std::move(romIds_));
        romIds_.clear();
        if (!database_->finishCommit()) {
            fail(database_->lastError());
            return;
        }
        {
            char line[200];
            std::snprintf(line, sizeof(line), "scan: saved the game lists in %lld ms; the scan took %lld ms in all", nowMs() - phaseStartedMs_, nowMs() - scanStartedMs_);
            DebugLog::info(line);
        }
        if (ids_) ids_->report();
        db::cache::persist();   // what the scan read of the files is worth minutes
        state_ = State::Done;
        return;
    }

    default:
        return;
    }
}
