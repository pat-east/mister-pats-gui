#include <algorithm>
#include <atomic>
#include <dirent.h>
#include <map>
#include <set>
#include <fstream>
#include <sstream>
#include <ctime>
#include <memory>
#include <mutex>
#include <strings.h>
#include <unistd.h>

#include <sys/stat.h>

#include "api/ApiLibrary.h"
#include "api/LibrarySource.h"
#include "Storage.h"
#include "db/Database.h"
#include "Favorites.h"
#include "GameFacts.h"
#include "GameInfoStore.h"
#include "GameSearch.h"
#include "LaunchBoxMetadata.h"
#include "LibretroMetadata.h"
#include "HiddenSystems.h"
#include "GameScreenshotService.h"
#include "History.h"
#include "Preferences.h"
#include "VersionChoice.h"
#include "GameLibrary.h"
#include "Archive.h"
#include "CoreAssociations.h"
#include "RomId.h"
#include "Paths.h"

namespace api {
namespace {

// Reads the device's own library classes. The library stays in memory, with what was asked of it: building it (and grouping the versions of
// each system) takes seconds. It is read again when something it was built from has changed.

// What it was built from, as one value. Empty without the database: then it is only kept for a while.
std::string libraryStamp() {
    db::Database *d = storage::useSqlite() ? db::open(storage::kDatabaseFile) : nullptr;
    if (!d) return std::string();
    std::string stamp = db::changeStamp(*d);   // the GUI's writes: the game list, the settings
    for (const std::string &path : BaseGameLibrary::watchedPaths()) {   // cores installed or removed, the slot overrides
        struct stat st;
        stamp += '|';
        if (stat(path.c_str(), &st) == 0) stamp += std::to_string(st.st_mtime) + "." + std::to_string(st.st_size);
    }
    for (const std::string &mount : GameDatabase::mountPoints()) stamp += '|' + mount;   // a drive plugged in or out
    return stamp;
}

// What the database says the files are, read again with the list the ids go with (and when older than it may be): ids are asked for one
// path at a time.
std::atomic<bool> idsStale{true};

FileIds fileIds(const std::string &path) {
    static std::mutex mutex;
    static std::map<std::string, FileIds> known;
    static std::string stamp;
    static time_t at = 0, looked = 0;
    std::lock_guard<std::mutex> lock(mutex);
    bool stale = idsStale.exchange(false);
    const time_t now = time(nullptr);
    if (stale || now != looked) {   // once a second at most: this is called for every file of a list
        looked = now;
        const std::string current = libraryStamp();
        stale = stale || current != stamp || (current.empty() && now - at > 20);
        stamp = current;
    }
    if (stale) {
        known.clear();
        if (storage::useSqlite())
            if (db::Database *d = storage::database()) {
                const std::vector<db::Identity> files = db::identities(*d);
                std::map<std::string, int> uses;
                for (const db::Identity &file : files) ++uses[file.romId];
                // Two files sharing a sampled id (or two MSU-1 packs with one ROM) may differ: they keep the id of their path, so that each can
                // still be named.
                for (const db::Identity &file : files)
                    known[file.path] = {file.game, uses[file.romId] == 1 || romid::interchangeable(file.romId, file.path) ? file.romId : std::string(), file.former};
            }
        at = now;
    }
    const auto found = known.find(path);
    return found == known.end() ? FileIds() : found->second;
}

std::string extensionOf(const std::string &path) {
    const size_t dot = path.find_last_of('.');
    return dot == std::string::npos ? std::string() : path.substr(dot);
}
bool isBmp(const std::string &path) { return extensionOf(path) == ".bmp"; }
bool isPicture(const std::string &path) {
    const std::string ext = extensionOf(path);
    return ext == ".bmp" || ext == ".jpg" || ext == ".png";
}

class DeviceLibrary : public LibrarySource {
public:
    DeviceLibrary() { setIdSource(&fileIds); }
    std::vector<LibSystem> systems() override {
        std::lock_guard<std::mutex> lock(mutex_);
        const GameLibrary &library = fresh();
        HiddenSystems hidden;
        hidden.load();
        std::vector<LibSystem> out;
        for (const GameSystem &s : library.systems()) {
            LibSystem item;
            item.name = s.name;
            item.group = s.group;
            item.hidden = hidden.contains(s.name);
            item.arcade = s.isArcade;
            item.hasCore = s.launchable();
            for (const DatabaseSystem &d : library.database().systems())
                if (d.key == s.dbKey) { item.gameCount = long(d.shown()); break; }
            if (item.gameCount > 0) out.push_back(item);
        }
        std::sort(out.begin(), out.end(), [](const LibSystem &a, const LibSystem &b) { return strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
        return out;
    }

    bool gameInfoAvailable() override {
        std::lock_guard<std::mutex> lock(mutex_);
        const GameLibrary &library = fresh();
        for (const GameSystem &s : library.systems()) {
            if (s.dbKey.empty()) continue;
            if (access(LibretroMetadata::cacheFile(LibretroMetadata::kDirectory, s.dbKey).c_str(), R_OK) == 0 ||
                access(LaunchBoxMetadata::cacheFile(LaunchBoxMetadata::kDirectory, s.dbKey).c_str(), R_OK) == 0) return true;
        }
        return false;
    }

    std::vector<LibGame> gamesOf(const std::string &systemName, bool withFacts) override {
        std::lock_guard<std::mutex> lock(mutex_);
        const GameLibrary &library = fresh();
        const GameSystem *system = library.findSystem(systemName);
        std::vector<LibGame> out;
        if (!system) return out;
        LibretroMetadata libretro;
        LaunchBoxMetadata launchBox;
        if (withFacts && !system->dbKey.empty()) {
            libretro.load(LibretroMetadata::cacheFile(LibretroMetadata::kDirectory, system->dbKey));
            launchBox.load(LaunchBoxMetadata::cacheFile(LaunchBoxMetadata::kDirectory, system->dbKey));
        }
        for (const Game &g : library.gamesOf(*system, true)) {
            LibGame item;
            item.path = g.path;
            item.title = g.name;
            item.media = g.media;
            item.former = g.former;
            for (const Game::Variant &v : g.versions) item.versions.push_back({v.path, v.label});
            if (!item.versions.empty()) item.path = item.versions.front().path;
            if (withFacts) {
                GameMeta a, b, merged;
                bool haveA = libretro.lookup(g.name, a), haveB = launchBox.lookup(g.name, b);
                for (const std::string &former : g.former) {   // renamed or merged: the facts may be under a name it had
                    if (!haveA) haveA = libretro.lookup(former, a);
                    if (!haveB) haveB = launchBox.lookup(former, b);
                }
                if (gamefacts::merge(haveA, a, haveB, b, merged)) {
                    item.facts = {true, merged.developer, merged.publisher, merged.genre, merged.year, merged.players, merged.rating, merged.ratingVotes};
                }
            }
            out.push_back(std::move(item));
        }
        return out;
    }

    // The picture file to serve (a regular file, at most 8 MB), empty when there is none. Covers: the BMP the screens use in that size, the
    // smallest file there is; for "detail" the BMP is the larger one and only taken when there is no JPEG or PNG.
    std::string artPath(const std::string &systemName, const LibGame &game, const std::string &kind, const std::string &size, int index) {
        std::vector<std::string> candidates;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const GameLibrary &library = fresh();
            const GameSystem *system = library.findSystem(systemName);
            if (!system) return std::string();
            if (kind == "cover") {
                const ArtworkVariant variant = size == "small" ? ArtworkVariant::Small : size == "home" ? ArtworkVariant::Home : size == "detail" ? ArtworkVariant::Detail : ArtworkVariant::Grid;
                std::vector<std::string> paths{game.path};
                for (const LibVersion &v : game.versions) paths.push_back(v.path);
                for (const std::string &path : paths) {
                    const Game made = GameLibrary::makeGame(*system, path, variant);
                    candidates.insert(candidates.end(), made.boxartCandidates.begin(), made.boxartCandidates.end());
                }
            } else {
                const std::string directory = std::string(MISTER_PAT_ROOT) + "/game-screenshots/" + gameScreenshotKey(system->dbKey.empty() ? system->name : system->dbKey, game.media.empty() ? game.title : game.media);
                std::vector<std::string> shots;
                for (int i = 1; i <= 4; ++i) shots.push_back(directory + "/screenshot-" + std::to_string(i) + ".jpg");
                shots.push_back(directory + "/libretro-screenshot.jpg");
                std::vector<std::string> found;
                for (const std::string &s : shots) if (access(s.c_str(), R_OK) == 0) found.push_back(s);
                if (found.empty()) {   // like the GUI: the game's own picture next to it
                    const Game made = GameLibrary::makeGame(*system, game.path, ArtworkVariant::Detail);
                    for (const std::string &s : made.backgroundCandidates) if (access(s.c_str(), R_OK) == 0) { found.push_back(s); break; }
                }
                if (index < 0 || index >= int(found.size())) return std::string();
                candidates.push_back(found[size_t(index)]);
            }
        }
        if (size == "detail")
            std::stable_partition(candidates.begin(), candidates.end(), [](const std::string &c) { return !isBmp(c); });
        for (const std::string &path : candidates) {
            if (!isPicture(path)) continue;
            struct stat st;
            if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > (8 << 20)) continue;
            return path;
        }
        return std::string();
    }

    // One directory listing per cover folder instead of a lookup per candidate name: on exFAT a name that is not there costs tens of milliseconds in a big folder.
    std::vector<bool> hasCovers(const std::string &systemName, const std::vector<LibGame> &games) override {
        std::vector<std::vector<std::string>> candidates(games.size());
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const GameLibrary &library = fresh();
            const GameSystem *system = library.findSystem(systemName);
            if (!system) return std::vector<bool>(games.size(), false);
            for (size_t i = 0; i < games.size(); ++i) {
                std::vector<std::string> paths{games[i].path};
                for (const LibVersion &v : games[i].versions) paths.push_back(v.path);
                for (const std::string &path : paths) {
                    const Game made = GameLibrary::makeGame(*system, path, ArtworkVariant::Grid);
                    for (const std::string &c : made.boxartCandidates) {
                        if (isPicture(c)) candidates[i].push_back(c);
                    }
                }
            }
        }
        std::map<std::string, std::set<std::string>> listings;   // folder -> file names, read once
        auto listing = [&](const std::string &dir) -> const std::set<std::string> & {
            auto found = listings.find(dir);
            if (found != listings.end()) return found->second;
            std::set<std::string> names;
            if (DIR *d = opendir(dir.c_str())) {
                while (const dirent *e = readdir(d)) names.insert(e->d_name);
                closedir(d);
            }
            return listings.emplace(dir, std::move(names)).first->second;
        };
        std::vector<bool> out(games.size(), false);
        for (size_t i = 0; i < games.size(); ++i) {
            for (const std::string &c : candidates[i]) {
                const size_t slash = c.find_last_of('/');
                if (slash == std::string::npos) continue;
                if (listing(c.substr(0, slash)).count(c.substr(slash + 1))) { out[i] = true; break; }
            }
        }
        return out;
    }

    bool hasArt(const std::string &systemName, const LibGame &game, const std::string &kind, int index) override {
        return !artPath(systemName, game, kind, "grid", index).empty();
    }

    bool art(const std::string &systemName, const LibGame &game, const std::string &kind, const std::string &size, int index, std::string &bytes, std::string &mime) override {
        const std::string path = artPath(systemName, game, kind, size, index);
        if (path.empty()) return false;
        std::ifstream in(path, std::ios::binary);
        std::ostringstream all;
        all << in.rdbuf();
        if (!in && !in.eof()) return false;
        bytes = all.str();
        const std::string ext = extensionOf(path);
        mime = ext == ".bmp" ? "image/bmp" : ext == ".png" ? "image/png" : "image/jpeg";
        return true;
    }

    void invalidate() override {
        std::lock_guard<std::mutex> lock(mutex_);
        library_.reset();
        idsStale = true;
    }

    std::vector<std::string> favoritePaths() override {
        Favorites favorites;
        favorites.load();
        std::vector<std::string> out;
        for (const FavoriteEntry &e : favorites.entries()) out.push_back(e.path);
        return out;
    }

    std::vector<std::string> recentPaths() override {
        History history;
        history.load();
        std::vector<std::string> out;
        for (const HistoryEntry &e : history.entries()) out.push_back(e.path);
        return out;
    }

    std::string recentVersion(const std::string &systemName, const std::string &title, const std::vector<std::string> &paths) override {
        VersionChoice choice;
        choice.load();
        const std::string chosen = choice.lookup(systemName, title, paths);   // what the GUI's plain start would take
        if (!chosen.empty()) return chosen;
        History history;
        history.load();
        return history.mostRecentVersion(systemName, title, paths);
    }

    std::string gamePathOf(const std::string &systemName, const std::string &versionPath) override {
        for (const LibGame &g : gamesOf(systemName, false)) {
            if (g.path == versionPath) return g.path;
            for (const LibVersion &v : g.versions) if (v.path == versionPath) return g.path;
        }
        return versionPath;
    }

    RaRom raRom(const std::string &systemName, const std::string &versionPath) override {
        std::lock_guard<std::mutex> lock(mutex_);
        const GameSystem *system = fresh().findSystem(systemName);
        if (!system || system->isArcade || system->core.empty()) return RaRom();
        RaRom rom{system->core, versionPath};
        if (GameLibrary::makeGame(*system, versionPath).isArchive()) {
            const std::string inner = Archive::findRom(versionPath, system->romExts);
            if (inner.empty()) return RaRom();
            rom.file = versionPath + "/" + inner;   // as the GUI names it (AppLibraryAdapter::gameAchievements)
        }
        return rom;
    }

    // The text the GUI shows (AppLibraryAdapter::detail()): ScreenScraper first, else TheGamesDB, stored under the system and the title
    // as the GUI lists it. With "Organize game versions" off the GUI lists every file under its own name, so those names are asked then.
    // The keys the game's stored information may be under (GameInfoStore), the likeliest first.
    std::vector<std::string> infoKeys(const std::string &systemName, const LibGame &game, const Preferences &preferences) {
        std::string key;
        std::vector<std::string> titles;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const GameLibrary &library = fresh();
            const GameSystem *system = library.findSystem(systemName);
            if (!system) return {};
            key = system->dbKey.empty() ? system->name : system->dbKey;
            if (preferences.organizeGameVersions()) titles.push_back(game.media.empty() ? game.title : game.media);
            else {
                std::vector<std::string> paths;
                for (const LibVersion &v : game.versions) paths.push_back(v.path);
                if (paths.empty()) paths.push_back(game.path);
                const std::vector<Game> &files = library.gamesOf(*system, false);
                for (const std::string &path : paths)
                    for (const Game &g : files)
                        if (g.path == path) { titles.push_back(g.fileName()); break; }
            }
        }
        std::vector<std::string> out;
        for (const std::string &title : titles) out.push_back(gameScreenshotKey(key, title));
        return out;
    }

    std::string overview(const std::string &systemName, const LibGame &game) override {
        Preferences preferences;
        preferences.load();
        for (const std::string &id : infoKeys(systemName, game, preferences)) {
            GameInfoStore::Info screenScraper, theGamesDb;
            GameInfoStore::load(GameInfoStore::directory(), id, GameInfoStore::Source::ScreenScraper, screenScraper);
            GameInfoStore::load(GameInfoStore::directory(), id, GameInfoStore::Source::TheGamesDB, theGamesDb);
            const std::string text = GameInfoStore::merged(screenScraper, theGamesDb).overview;
            if (!text.empty()) return text;
        }
        return std::string();
    }

    void sourceFacts(const std::string &systemName, const LibGame &game, LibFacts &facts) override {
        Preferences preferences;
        preferences.load();
        GameInfoStore::Info fromSs, fromTgdb;
        for (const std::string &id : infoKeys(systemName, game, preferences)) {
            GameInfoStore::load(GameInfoStore::directory(), id, GameInfoStore::Source::ScreenScraper, fromSs);
            GameInfoStore::load(GameInfoStore::directory(), id, GameInfoStore::Source::TheGamesDB, fromTgdb);
            if (!fromSs.empty() || !fromTgdb.empty()) break;
        }
        std::string key;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (const GameSystem *system = fresh().findSystem(systemName)) key = system->dbKey;
        }
        // The same resolver as the GUI's (GameFacts.h), in the user's order of the sources.
        LibretroMetadata libretroData;
        LaunchBoxMetadata launchBoxData;
        if (!key.empty()) {
            libretroData.load(LibretroMetadata::cacheFile(LibretroMetadata::kDirectory, key));
            launchBoxData.load(LaunchBoxMetadata::cacheFile(LaunchBoxMetadata::kDirectory, key));
        }
        GameMeta libretro, launchBox, screenScraper, theGamesDb, out;
        bool haveLibretro = libretroData.lookup(game.title, libretro), haveLaunchBox = launchBoxData.lookup(game.title, launchBox);
        for (const std::string &former : game.former) {
            if (!haveLibretro) haveLibretro = libretroData.lookup(former, libretro);
            if (!haveLaunchBox) haveLaunchBox = launchBoxData.lookup(former, launchBox);
        }
        screenScraper.developer = fromSs.developer;
        screenScraper.publisher = fromSs.publisher;
        screenScraper.genre = fromSs.genre;
        screenScraper.year = fromSs.year;
        screenScraper.players = fromSs.players;
        screenScraper.rating = fromSs.rating;
        theGamesDb.year = fromTgdb.year;
        theGamesDb.players = fromTgdb.players;
        gamefacts::Answers answers;
        if (haveLibretro) answers.libretro = &libretro;
        if (haveLaunchBox) answers.launchBox = &launchBox;
        answers.screenScraper = &screenScraper;
        answers.theGamesDb = &theGamesDb;
        if (!gamefacts::resolve(answers, out)) return;
        facts = {true, out.developer, out.publisher, out.genre, out.year, out.players, out.rating, out.ratingVotes};
    }

    long long fileSize(const std::string &path) override {
        struct stat st;
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return -1;
        return (long long)st.st_size;
    }

private:
    const GameLibrary &fresh() {
        const time_t now = time(nullptr);
        const std::string stamp = libraryStamp();   // before reading: a change while it is read is seen next time
        if (!library_ || stamp != stamp_ || (stamp.empty() && now - loadedAt_ > 20)) {
            library_.reset(new GameLibrary());
            Preferences().load();   // the game folders (GameFolders.h), as the GUI has them now
            associations_.load();   // the user's choice of a core per system, so "hasCore" says what the GUI would do
            library_->setCoreAssociations(&associations_);
            library_->load();
            idsStale = true;
            stamp_ = stamp;
            loadedAt_ = now;
        }
        return *library_;
    }

    std::mutex mutex_;
    std::unique_ptr<GameLibrary> library_;
    CoreAssociations associations_{MISTER_PAT_ROOT "/core-associations.txt"};
    std::string stamp_;
    time_t loadedAt_ = 0;
};

}  // namespace

std::shared_ptr<LibrarySource> makeLibrarySource() { return std::make_shared<DeviceLibrary>(); }

}  // namespace api
