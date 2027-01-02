#include "GameFacts.h"
#include "GameNames.h"
#include "RegionOrder.h"
#include "app/SystemNames.h"
#include "GameInfoStore.h"
#include "bridge/AppLibraryAdapter.h"
#include "bridge/settings/BiosReportAdapter.h"

#include <algorithm>
#include <tuple>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <set>
#include <sys/stat.h>
#include <strings.h>
#include <unistd.h>

#include "Alphabet.h"
#include "VersionChoice.h"
#include "Archive.h"
#include "DebugLog.h"
#include "DiscBackup.h"
#include "FolderTabs.h"
#include "GameDatabase.h"
#include "MediaScraper.h"
#include "MraFile.h"
#include "MsuCheats.h"
#include "GameSearch.h"
#include "GameView.h"
#include "bridge/ImageConvert.h"

using namespace patsgui;

namespace {

ArtworkVariant variantFor(ArtSize size) {
    switch (size) {
        case ArtSize::Small:  return ArtworkVariant::Small;
        case ArtSize::Grid:   return ArtworkVariant::Grid;
        case ArtSize::Home:   return ArtworkVariant::Home;
        case ArtSize::Detail: return ArtworkVariant::Detail;
    }
    return ArtworkVariant::Grid;
}

// A disk image of a computer's floppy drive; a game whose versions are all such files has the floppies of one game as versions.
bool isFloppyImage(const std::string &path) {
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot + 1);
    for (char &c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    static const std::set<std::string> kinds = {"d64", "g64", "d81", "d71", "adf", "adz", "dms", "ipf", "st", "msa", "dim", "dsk",
                                                "do", "po", "nib", "woz", "d88", "ssd", "dsd", "atr", "xfd"};
    return kinds.count(ext) > 0;
}

// Which floppy of a set starts first: lower is better. A boot disk, then disk 1, then side A, then the rest in order; a save disk never.
int floppyStartRank(const std::string &label) {
    std::string l = label;
    for (char &c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (l.find("save") != std::string::npos) return 1000;
    const auto has = [&l](const char *word) { return l.find(word) != std::string::npos; };
    const auto numbered = [&l](const char *word, char digit) {   // "disk 1" or "file 1", not "disk 10"
        for (size_t at = l.find(word); at != std::string::npos; at = l.find(word, at + 1)) {
            size_t i = at + std::strlen(word);
            while (i < l.size() && l[i] == ' ') ++i;
            if (i < l.size() && l[i] == digit && (i + 1 >= l.size() || !std::isdigit(static_cast<unsigned char>(l[i + 1])))) return true;
        }
        return false;
    };
    int rank = 100;
    if (has("boot")) rank = 0;
    else if (numbered("disk", '1') || numbered("disc", '1') || numbered("file", '1')) rank = 10;
    else if (has("side a")) rank = 20;
    if (has("side b")) ++rank;
    return rank;
}

// The order versions are offered in (RegionOrder.h): by region, then a release before a beta or prototype, then the higher revision.
std::tuple<int, bool, int> versionRank(const std::string &label) {
    const std::vector<std::string> tags = {label};
    return std::make_tuple(regions::rankOfName("(" + label + ")"), !gamenames::releaseOf(tags).empty(), -gamenames::revisionOf(tags));
}

// The floppies of one game, not only its regions: every version is a disk image and a label names a disk, a side or a save disk.
bool isFloppySet(const std::vector<std::pair<std::string, std::string>> &versions) {   // path, label
    if (versions.size() < 2) return false;
    bool named = false;
    for (const auto &v : versions) {
        if (!isFloppyImage(v.first)) return false;
        std::string l = v.second;
        for (char &c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (l.find("disk") != std::string::npos || l.find("disc") != std::string::npos || l.find("side") != std::string::npos) named = true;
    }
    return named;
}

std::string baseName(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

constexpr size_t kMaxConverted = 400;   // converted covers kept; about the ImageCache's own entry limit

}  // namespace

AppLibraryAdapter::AppLibraryAdapter(Context &context) : context_(context) {
    libraryRevision_ = context.libraryRevision;
    imageGeneration_ = context.images.generation();
    discTabAvailable_ = computeDiscTabAvailable();
    // A running backup must not be cut off by the attract mode starting a game.
    context.busyProbes.push_back([this] { return backupJob_.active(); });
}

// Classic's rule for the Disc tab (App::visibleTabs(), App::render()): a drive is present and the Disc package is
// installed, set up and has a compatible MGL.
bool AppLibraryAdapter::computeDiscTabAvailable() const {
    const auto drive = context_.discDrive.snapshot();
    const auto cores = context_.discCores.snapshot();
    return drive.state != DiscDriveService::MediaState::NoDrive && cores.alternateMainInstalled &&
           cores.scopedMainConfigured && cores.hasAnyCompatibleMgl();
}

bool AppLibraryAdapter::ready(const Context &context) { return !context.library.systems().empty(); }

bool AppLibraryAdapter::organize() const { return context_.preferences.organizeGameVersions(); }

const GameSystem *AppLibraryAdapter::system(const SystemId &id) const { return context_.library.findSystem(id); }

const Game *AppLibraryAdapter::findGame(const GameSystem &sys, const std::string &path) const {
    for (const Game &game : context_.library.gamesOf(sys, organize())) {
        if (game.path == path) return &game;
        for (const Game::Variant &version : game.versions)
            if (version.path == path) return &game;
    }
    return nullptr;
}

GameInfo AppLibraryAdapter::info(const GameSystem &sys, const Game &game) const {
    GameInfo g;
    g.ref = {sys.name, game.path};
    g.title = game.name;
    g.systemName = sys.name;
    g.favorite = isFavoriteGame(context_.favorites, game);
    g.versionCount = std::max(1, int(game.versions.size()));
    if (const ArcadeEntry *entry = arcadeFor(game)) fillArcade(g, entry->mraPath);
    return g;
}

const ArcadeEntry *AppLibraryAdapter::arcadeFor(const std::string &path) const {
    if (arcadeIndex_.empty()) return nullptr;
    const auto found = arcadeIndex_.find(path);
    return found == arcadeIndex_.end() ? nullptr : &arcadeEntries_[found->second];
}

const ArcadeEntry *AppLibraryAdapter::arcadeFor(const Game &game) const {
    if (arcadeIndex_.empty()) return nullptr;
    if (const ArcadeEntry *entry = arcadeFor(game.path)) return entry;
    for (const Game::Variant &version : game.versions)
        if (const ArcadeEntry *entry = arcadeFor(version.path)) return entry;
    return nullptr;
}

// The core file an arcade game's .mra resolves to, read from that one file (cheap), so it does not depend on the Arcade check having run.
std::string AppLibraryAdapter::coreFileOf(const std::string &mraPath) const {
    if (const ArcadeEntry *entry = arcadeFor(mraPath)) return entry->coreFound ? entry->coreFile : std::string();
    ArcadeEntry entry;
    if (!MraFile::parse(mraPath, entry)) return std::string();
    MraFile::resolveCore(entry);
    return entry.coreFound ? entry.coreFile : std::string();
}

void AppLibraryAdapter::fillArcade(GameInfo &info, const std::string &path) const {
    const ArcadeEntry *entry = arcadeFor(path);
    if (!entry) return;
    info.year = entry->year;
    info.manufacturer = entry->manufacturer;
    info.category = entry->category;
    info.checked = true;
    info.works = entry->mightWork();
    info.coreFound = entry->coreFound;
    info.romFound = entry->romFound;
    info.romCrcOk = entry->romCrcOk;
}

const Game &AppLibraryAdapter::gameAt(const Item &item) const {
    return context_.library.gamesOf(context_.library.systems()[item.system], organize())[item.index];
}

const AppLibraryAdapter::SystemMeta &AppLibraryAdapter::metaFor(const GameSystem &sys) const {
    auto found = meta_.find(sys.dbKey);
    if (found == meta_.end()) {
        found = meta_.emplace(sys.dbKey, SystemMeta()).first;
        if (!sys.dbKey.empty()) {
            found->second.libretro.load(LibretroMetadata::cacheFile(LibretroMetadata::kDirectory, sys.dbKey));
            found->second.launchBox.load(LaunchBoxMetadata::cacheFile(LaunchBoxMetadata::kDirectory, sys.dbKey));
        }
    }
    return found->second;
}

namespace {
// A renamed or merged game is also looked up under the names it had.
template <class Source> bool factsOf(const Source &source, const Game &game, GameMeta &facts) {
    if (source.lookup(game.name, facts)) return true;
    for (const std::string &former : game.former)
        if (source.lookup(former, facts)) return true;
    return false;
}
}  // namespace

bool AppLibraryAdapter::metaOf(const GameSystem &sys, const Game &game, GameMeta &out) const {
    const SystemMeta &meta = metaFor(sys);
    GameMeta libretro, launchBox;
    const bool fromLibretro = factsOf(meta.libretro, game, libretro);
    const bool fromLaunchBox = factsOf(meta.launchBox, game, launchBox);
    return gamefacts::merge(fromLibretro, libretro, fromLaunchBox, launchBox, out);
}

using gamefacts::decadeOf;
using gamefacts::firstNumber;

// Does the game pass the filter? `skip`: leave that one filter out (the counts of its values are about the games the other filters let by).
bool AppLibraryAdapter::matches(const GameSystem &sys, const Game &game, const FilterField *skip) const {
    GameFilter f = filter_;
    if (skip) f.field(*skip).clear();
    if (!f.active()) return true;
    GameMeta m;
    if (!metaOf(sys, game, m)) return false;
    if (!f.genre.empty() && m.genre != f.genre) return false;
    if (!f.developer.empty() && m.developer != f.developer) return false;
    if (!f.publisher.empty() && m.publisher != f.publisher) return false;
    if (!f.decade.empty() && decadeOf(m.year) != f.decade) return false;
    if (!f.rating.empty() && !(std::atof(m.rating.c_str()) >= double(firstNumber(f.rating)))) return false;   // no rating (too few votes) never passes
    if (!f.players.empty()) {
        const int n = firstNumber(m.players), wanted = firstNumber(f.players);
        if (f.players.back() == '+' ? n < wanted : n != wanted) return false;
    }
    return true;
}

bool AppLibraryAdapter::passesFilter(const GameSystem &sys, const Game &game) const { return matches(sys, game, nullptr); }

const std::vector<AppLibraryAdapter::Item> *AppLibraryAdapter::itemsFor(const SystemId &scope, Works filter) {
    const bool narrowed = !scope.empty() && filter == Works::All && scope == folderSystem_ && !folder_.empty();
    if (!scope.empty() && filter == Works::All && !context_.onlyWithBoxart && !filter_.active() && !narrowed) return nullptr;
    const std::string key = scope + '\x1f' + std::to_string(int(filter)) + (narrowed ? '\x1f' + folder_ : std::string());
    const auto have = lists_.find(key);
    if (have != lists_.end()) return &have->second;
    // Built in one go: like the Classic "all games" list, the first call takes a moment on the device.
    std::vector<Item> items;
    const std::vector<GameSystem> &systems = context_.library.systems();
    for (size_t si = 0; si < systems.size(); ++si) {
        if (!scope.empty() && systems[si].name != scope) continue;
        const std::vector<Game> &games = context_.library.gamesOf(systems[si], organize());
        for (size_t gi = 0; gi < games.size(); ++gi) {
            if (filter != Works::All) {
                const ArcadeEntry *entry = arcadeFor(games[gi]);
                if (!entry || (filter == Works::Working) != entry->mightWork()) continue;
            }
            if (narrowed && !foldersFor(systems[si]).contains(folder_, games[gi])) continue;
            if (!passesFilter(systems[si], games[gi])) continue;
            if (context_.onlyWithBoxart) {   // --boxart-only: a cover file must exist (any of the candidates)
                // The list holds stubs; the candidates come from makeGame (the same ones the tiles ask for).
                const Game full = ::GameLibrary::makeGame(systems[si], games[gi].path, variantFor(ArtSize::Grid));
                bool has = false;
                for (const std::string &path : full.boxartCandidates)
                    if (access(path.c_str(), R_OK) == 0) { has = true; break; }
                if (!has) continue;
            }
            items.push_back({si, gi});
        }
    }
    if (scope.empty())
        std::stable_sort(items.begin(), items.end(), [this](const Item &a, const Item &b) {
            return strcasecmp(gameAt(a).name.c_str(), gameAt(b).name.c_str()) < 0;
        });
    return &lists_.emplace(key, std::move(items)).first->second;
}

bool AppLibraryAdapter::gameInfoAvailable() {
    if (gameInfoPresent_ < 0) {
        gameInfoPresent_ = 0;
        for (const GameSystem &sys : context_.library.systems())
            if (!sys.dbKey.empty() && (access(LibretroMetadata::cacheFile(LibretroMetadata::kDirectory, sys.dbKey).c_str(), R_OK) == 0 ||
                                       access(LaunchBoxMetadata::cacheFile(LaunchBoxMetadata::kDirectory, sys.dbKey).c_str(), R_OK) == 0)) {
                gameInfoPresent_ = 1;
                break;
            }
    }
    return gameInfoPresent_ == 1;
}

void AppLibraryAdapter::setGameFilter(const GameFilter &filter) {
    if (filter == filter_) return;
    filter_ = filter;
    lists_.clear();
    ++revision_;
}

// ---- The folder row of the Games tab

const SubFolders &AppLibraryAdapter::foldersFor(const GameSystem &sys) {
    const auto have = folders_.find(sys.name);
    if (have != folders_.end()) return have->second;
    // The arcade list is sorted by the check and by its own groups, and its folders are MiSTer's.
    return folders_.emplace(sys.name, sys.isArcade ? SubFolders() : SubFolders(sys, context_.library.gamesOf(sys, organize()))).first->second;
}

std::vector<GameFolder> AppLibraryAdapter::gameFolders(const SystemId &id) {
    std::vector<GameFolder> out;
    if (const GameSystem *sys = id.empty() ? nullptr : system(id))
        for (const SubFolders::Folder &f : foldersFor(*sys).list()) out.push_back({f.key, f.label, f.games, FolderTabs::shared().hidden(sys->dbKey, f.key)});
    return out;
}

void AppLibraryAdapter::setGameFolder(const SystemId &id, const std::string &key) {
    if (key == folder_ && (id == folderSystem_ || key.empty())) return;
    folderSystem_ = id;
    folder_ = key;
    ++revision_;
}

std::string AppLibraryAdapter::rememberedFolder(const SystemId &id) {
    const GameSystem *sys = id.empty() ? nullptr : system(id);
    return sys && !sys->dbKey.empty() ? FolderTabs::shared().chosen(sys->dbKey) : std::string();
}

void AppLibraryAdapter::rememberFolder(const SystemId &id, const std::string &key) {
    const GameSystem *sys = id.empty() ? nullptr : system(id);
    if (sys && !sys->dbKey.empty()) FolderTabs::shared().choose(sys->dbKey, key);
}

void AppLibraryAdapter::setFolderHidden(const SystemId &id, const std::string &key, bool hidden) {
    const GameSystem *sys = id.empty() ? nullptr : system(id);
    if (sys && !sys->dbKey.empty()) FolderTabs::shared().setHidden(sys->dbKey, key, hidden);
}

std::vector<FilterChoice> AppLibraryAdapter::filterChoices(FilterField field, const SystemId &scope) {
    std::map<std::string, int> counts;
    for (const GameSystem &sys : context_.library.systems()) {
        if (!scope.empty() && sys.name != scope) continue;   // the games of the list the filter is for
        if (sys.dbKey.empty() || metaFor(sys).size() == 0) continue;
        for (const Game &game : context_.library.gamesOf(sys, organize())) {
            if (!scope.empty() && scope == folderSystem_ && !folder_.empty() && !foldersFor(sys).contains(folder_, game)) continue;
            if (!matches(sys, game, &field)) continue;       // the other filters apply: each count is what choosing that value would leave
            GameMeta m;
            if (!metaOf(sys, game, m)) continue;
            std::string value;
            switch (field) {
                case FilterField::Genre: value = m.genre; break;
                case FilterField::Developer: value = m.developer; break;
                case FilterField::Publisher: value = m.publisher; break;
                case FilterField::Decade: value = decadeOf(m.year); break;
                case FilterField::Rating: {
                    const double stars = std::atof(m.rating.c_str());
                    if (stars >= 3.0) ++counts["3+"];   // one game counts for every "n stars and up" it satisfies
                    if (stars >= 4.0) ++counts["4+"];
                    break;
                }
                case FilterField::Players: {
                    const int n = firstNumber(m.players);
                    if (n >= 1) {   // one game counts for every "n or more" it satisfies
                        ++counts[n == 1 ? "1" : "2+"];
                        if (n >= 3) ++counts["3+"];
                        if (n >= 4) ++counts["4+"];
                    }
                    break;
                }
            }
            if (!value.empty()) ++counts[value];
        }
    }
    std::vector<FilterChoice> out;
    for (const auto &entry : counts) out.push_back({entry.first, entry.second});   // the map's order: by name, "1" < "2+"
    return out;
}

void AppLibraryAdapter::dropCaches() {
    counts_.clear();
    lists_.clear();
    folders_.clear();
    meta_.clear();
    gameInfoPresent_ = -1;
    groupIndex_.clear();
    listGames_.clear();
    converted_.clear();
    systemIcons_.clear();
    iconsWarm_ = false;
    warmSeconds_ = 0.0f;
    searches_.clear();
    previewKey_.clear();
}

void AppLibraryAdapter::refresh() {
    // Favorites, history and hidden flags are read from memory; they change only through the adapter
    // or Classic screens, so one revision bump makes the tabs ask again.
    ++revision_;
}

// ---- per frame

// The console icons are asked for before the Systems tab is first drawn (the splash screen is still up), so the tab has them: a request
// decodes on a worker, and an icon is kept (systemIcons_) once it is asked for again after it arrived. Called every frame until every icon of
// a visible system is kept. It stops after 8 seconds in any case (an icon that cannot be read must not hold the splash).
void AppLibraryAdapter::warmSystemIcons(float deltaSeconds) {
    if (iconsWarm_) return;
    if (++warmFrames_ < 3) return;   // the screen has set the display mode by now (the compact grid keeps its own icon size)
    warmSeconds_ += deltaSeconds;
    bool all = true;
    for (const GameSystem &sys : context_.library.systems()) {
        if (!context_.library.hasGames(sys) || context_.hiddenSystems.contains(sys.name) || context_.icons.pathFor(sys.name).empty()) continue;
        if (!systemArt(sys.name, ArtSize::Grid).image) all = false;
    }
    if (all || warmSeconds_ > 8.0f) {
        iconsWarm_ = true;
        DebugLog::info("boot: console icons ready after " + std::to_string(int(warmSeconds_ * 1000.0f)) + " ms" + (all ? "" : " (gave up)"));
    }
}

void AppLibraryAdapter::update(float deltaSeconds) {
    {   // a different box art was saved: the pictures of that game on screen and in the caches are the old ones
        std::string savedPath;
        if (context_.boxartChooser && context_.boxartChooser->takeSaved(savedPath)) coverChanged(boxartGame_.system, savedPath);
    }
    if (MediaScraper *scraper = context_.settingsHost.scraper) {   // a box art run that wrote over covers ended: the old pictures go
        if (scraper->running()) artworkWasRunning_ = true;
        else if (artworkWasRunning_) {
            artworkWasRunning_ = false;
            if (scraper->replaced()) {
                context_.images.clear();
                convertedFull_ = true;
            }
        }
    }
    if (convertedFull_) {   // between two frames: nothing drawn is waiting to be committed
        converted_.clear();
        convertedFull_ = false;
        ++revision_;
    }
    if (libraryRevision_ != context_.libraryRevision) {
        libraryRevision_ = context_.libraryRevision;
        dropCaches();
        ++revision_;
    }
    if (gameInfoRevision_ != context_.gameInfoRevision) {   // Settings -> Game data -> Game info wrote files
        gameInfoRevision_ = context_.gameInfoRevision;
        meta_.clear();
        gameInfoPresent_ = -1;
        lists_.clear();
        ++revision_;
    }
    if (context_.images.generation() != imageGeneration_) {
        imageGeneration_ = context_.images.generation();
        ++revision_;
    }
    warmSystemIcons(deltaSeconds);
    discTabTimer_ -= deltaSeconds;
    if (discTabTimer_ <= 0.0f) {   // once a second: two small mutex-guarded copies, no file access
        discTabTimer_ = 1.0f;
        discTabAvailable_ = computeDiscTabAvailable();
    }
    iconCheckTimer_ -= deltaSeconds;
    if (iconCheckTimer_ <= 0.0f) {   // once a second, from memory: Icons::missingBitmaps() reads no file
        iconCheckTimer_ = 1.0f;
        const size_t missing = context_.icons.missingBitmaps().size();
        if (missing != iconsMissing_) {
            if (iconsMissing_ != size_t(-1)) {
                systemIcons_.clear();
                ++revision_;
            }
            iconsMissing_ = missing;
        }
    }
    stepCounts();
    stepArcade();
    stepSearch();

    // The preview: a new status line or video frame is something the Games tab has to redraw.
    if (context_.preview.revision() != previewRevision_) {
        previewRevision_ = context_.preview.revision();
        ++revision_;
    }
    if (context_.preview.videoPlaying()) {
        if (const uint32_t *frame = context_.preview.acquireFrame()) {
            const int w = context_.preview.videoWidth(), h = context_.preview.videoHeight();
            if (w > 0 && h > 0) {
                // The one reused image: allocated only when the video size changes (then the picture a view
                // drew is stale, so revision() changes); a new frame of the same size only bumps the serial.
                if (!previewImage_ || previewImage_->width() != w || previewImage_->height() != h) {
                    previewImage_ = std::make_shared<ui::Image>(w, h);
                    ++revision_;
                }
                // Decoded frames have no padding between rows and the image is contiguous: one memcpy.
                std::memcpy(previewImage_->row(0), frame, size_t(w) * size_t(h) * sizeof(uint32_t));
                previewImage_->setOpaque(true);
                ++previewSerial_;
            }
            context_.preview.releaseFrame();
        }
    }
    if (screenshots_) {
        // A lookup that ends with nothing (Missing) or with pictures is something the panel must redraw.
        const GameScreenshotService::Snapshot snap = screenshots_->snapshot();
        const bool timedOut = snap.state == GameScreenshotService::State::Searching && screenshotTimedOut();
        if (int(snap.state) != screenshotPhase_ || snap.screenshots.size() != screenshotCount_ ||
            (timedOut && !screenshotTimeoutSeen_)) {
            static const char *const names[] = {"idle", "searching", "ready", "missing"};
            DebugLog::info(std::string("game screenshots: ") + screenshotKey_ + " -> " +
                           (timedOut ? "timed out (shown as missing)" : names[int(snap.state)]) + "; pictures=" +
                           std::to_string(snap.screenshots.size()));
            screenshotPhase_ = int(snap.state);
            screenshotCount_ = snap.screenshots.size();
            screenshotTimeoutSeen_ = timedOut;
            ++revision_;   // every transition is drawn: Searching -> Ready, -> Missing, -> timed out
        }
    }

    // The disc is only watched (and its artwork fetched) while a tab asked about it last frame. The Disc
    // tab asks every frame while it is the active tab (PatsGuiScreen::update), as the Classic screen
    // polls in its own update(); without that a state change would never be seen without a redraw.
    // A lookup or a re-check that is under way keeps being watched even when no tab asked this frame, so its
    // end is seen and drawn.
    const bool inFlight = discPolled_ && (artSnap_.state == DiscArtworkService::State::Searching ||
                                          discSnap_.state == DiscDriveService::MediaState::Checking);
    if (discWanted_ || inFlight) {
        pollDisc();
        discWanted_ = false;
    }
    stepDiscLaunch();
    stepBackup();
}

void AppLibraryAdapter::pollDisc() {
    const DiscDriveService::Snapshot drive = context_.discDrive.snapshot();
    context_.discArtwork.request(drive);
    const DiscCoreManager::Status cores = context_.discCores.snapshot();
    const DiscArtworkService::Snapshot art = context_.discArtwork.snapshot();
    if (!discPolled_ || drive.generation != discSnap_.generation || drive.state != discSnap_.state ||
        drive.system != discSnap_.system || drive.title != discSnap_.title ||
        drive.identifier != discSnap_.identifier || drive.region != discSnap_.region ||
        drive.error != discSnap_.error || drive.model != discSnap_.model ||
        cores.inspectionRevision != coreSnap_.inspectionRevision ||
        cores.readyFor(drive.system) != coreSnap_.readyFor(discSnap_.system) ||
        art.state != artSnap_.state || art.boxart != artSnap_.boxart ||
        art.screenshots.size() != artSnap_.screenshots.size() || art.overview != artSnap_.overview ||
        art.releaseYear != artSnap_.releaseYear || art.players != artSnap_.players ||
        art.rating != artSnap_.rating || art.coop != artSnap_.coop ||
        context_.discInstaller.busy() != installerBusy_) {
        ++revision_;
        installerBusy_ = context_.discInstaller.busy();
    }
    if (art.state == DiscArtworkService::State::Searching && artSnap_.state != DiscArtworkService::State::Searching) {
        artSearchStarted_ = std::chrono::steady_clock::now();
        artTimeoutSeen_ = false;
    }
    if (art.state != artSnap_.state || art.screenshots.size() != artSnap_.screenshots.size()) {
        static const char *const names[] = {"idle", "searching", "ready", "missing"};
        DebugLog::info(std::string("disc artwork (tab): -> ") + names[int(art.state)] + "; screenshots=" +
                       std::to_string(art.screenshots.size()) + "; boxart=" + (art.boxart.empty() ? "none" : "yes"));
    }
    if (art.state == DiscArtworkService::State::Searching && !artTimeoutSeen_ &&
        std::chrono::steady_clock::now() - artSearchStarted_ > std::chrono::seconds(120)) {
        artTimeoutSeen_ = true;
        DebugLog::warn("disc artwork (tab): lookup ran 120 s without an answer; shown as none found");
        ++revision_;
    }
    discSnap_ = drive;
    coreSnap_ = cores;
    artSnap_ = art;
    discPolled_ = true;
}

void AppLibraryAdapter::stepArcade() {
    if (arcadeScan_.running() && !arcadeCancelled_) {
        arcadeScan_.step();
        // Classic (ArcadeGamesScreen::render) counts the entries that "might work" over scan_.entries(); the scan's own
        // workingFound() only counts when a limit is given. Counted incrementally: each entry once.
        const std::vector<ArcadeEntry> &found = arcadeScan_.entries();
        for (; arcadeCounted_ < found.size(); ++arcadeCounted_)
            if (found[arcadeCounted_].mightWork()) ++arcadeWorking_;
        ++revision_;   // progress
    }
    if (!arcadeCollected_ && arcadeScan_.finished()) {
        arcadeEntries_ = arcadeScan_.entries();
        arcadeIndex_.clear();
        for (size_t i = 0; i < arcadeEntries_.size(); ++i) arcadeIndex_[arcadeEntries_[i].mraPath] = i;
        arcadeCollected_ = true;
        lists_.clear();
        ++revision_;
    }
}

ArcadeScanState AppLibraryAdapter::arcadeScan() {
    ArcadeScanState s;
    switch (arcadeScan_.state()) {
        case ArcadeScan::State::Idle:  s.phase = ArcadeScanState::Phase::Idle; break;
        case ArcadeScan::State::Done:  s.phase = ArcadeScanState::Phase::Done; break;
        default:
            s.phase = arcadeCancelled_ ? ArcadeScanState::Phase::Idle : ArcadeScanState::Phase::Running;
            break;
    }
    s.progress = arcadeScan_.progress();
    s.total = int(arcadeScan_.total());
    s.checked = int(arcadeScan_.done());
    s.entries = int(arcadeCounted_);
    s.working = int(arcadeWorking_);
    return s;
}

void AppLibraryAdapter::startArcadeScan() {
    if (arcadeScan_.running() && !arcadeCancelled_) return;
    arcadeCancelled_ = false;
    arcadeCounted_ = arcadeWorking_ = 0;
    arcadeScan_.start();   // walks the drives: only ever on the user's request
    arcadeCollected_ = false;
    ++revision_;
}

void AppLibraryAdapter::cancelArcadeScan() {
    if (!arcadeScan_.running()) return;
    arcadeCancelled_ = true;
    ++revision_;
}

void AppLibraryAdapter::stepCounts() {
    // One system per frame: the first call for a big system can take a moment on the device.
    for (const GameSystem &sys : context_.library.systems()) {
        if (counts_.count(sys.name)) continue;
        counts_[sys.name] = int(context_.library.gamesOf(sys, organize()).size());
        ++revision_;
        return;
    }
}

// ---- systems

std::vector<SystemInfo> AppLibraryAdapter::systems() {
    std::vector<SystemInfo> out;
    for (const GameSystem &sys : context_.library.systems()) {
        if (!context_.library.hasGames(sys)) continue;
        SystemInfo s;
        s.id = sys.name;
        s.name = sys.name;
        s.group = sys.group;
        const auto count = counts_.find(sys.name);
        s.gameCount = count == counts_.end() ? -1 : count->second;
        s.hidden = context_.hiddenSystems.contains(sys.name);
        s.isArcade = sys.isArcade;
        s.noCore = !sys.launchable();
        out.push_back(std::move(s));
    }
    // Sorted by what is shown: with another first region a system has another name, and another place.
    const auto byShownName = [](const SystemInfo &a, const SystemInfo &b) {
        return strcasecmp(patsgui::regionalSystemName(a.name).c_str(), patsgui::regionalSystemName(b.name).c_str()) < 0;
    };
    std::sort(out.begin(), out.end(), [&](const SystemInfo &a, const SystemInfo &b) {
        if (a.group != b.group) return a.group < b.group;
        return byShownName(a, b);
    });
    for (size_t i = 0; i < out.size(); ++i) out[i].order = int(i);   // Systems tab: by group, then name
    std::sort(out.begin(), out.end(), byShownName);
    return out;
}

std::vector<patsgui::SystemCore> AppLibraryAdapter::systemCores() {
    std::vector<patsgui::SystemCore> out;
    for (const auto &row : context_.library.systemCores()) {
        patsgui::SystemCore s;
        s.id = row.key;
        s.name = row.name;
        s.core = row.core;
        s.version = row.version;
        s.chosen = row.chosen;
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<patsgui::CoreChoice> AppLibraryAdapter::coreChoices(const patsgui::SystemId &system) {
    std::vector<patsgui::CoreChoice> out;
    for (const auto &choice : context_.library.coreChoices(system)) {
        patsgui::CoreChoice c;
        c.id = choice.id;
        c.core = choice.core;
        c.version = choice.version;
        c.group = choice.group;
        c.current = choice.current;
        out.push_back(std::move(c));
    }
    return out;
}

bool AppLibraryAdapter::chooseCore(const patsgui::SystemId &system, const std::string &choiceId) {
    if (!context_.library.chooseCore(system, choiceId)) return false;
    ++revision_;   // the systems' cores changed: whatever was built from them is asked for again
    return true;
}

bool AppLibraryAdapter::arcadeVerdicts(std::vector<std::string> &working, std::vector<std::string> &broken) {
    if (!arcadeCollected_ || arcadeEntries_.empty()) return false;
    for (const ArcadeEntry &e : arcadeEntries_) (e.mightWork() ? working : broken).push_back(e.mraPath);
    return true;
}

std::vector<patsgui::SystemId> AppLibraryAdapter::systemsMissingBios() {
    return BiosReportAdapter::shared().systemsMissingBios();   // the system id is its name, as the catalog's system names are display names
}

bool AppLibraryAdapter::showArcadeInSystems() {
    return context_.preferences.showArcadeInConsoles();
}

void AppLibraryAdapter::setSystemHidden(const SystemId &id, bool hidden) {
    if (context_.hiddenSystems.contains(id) != hidden) {
        context_.hiddenSystems.toggle(id);   // saves itself
        ++revision_;
    }
}

Art AppLibraryAdapter::systemArt(const SystemId &id, ArtSize size) {
    // The prepared console icons are 163 px and the loader rejects a BMP larger than the bounds it is asked for, so the bounds are the
    // Grid's own 245 even where the compact display's grid cover is smaller (artBounds() would say 128 there). Compact: the icon is scaled
    // once, as it is loaded, to the cover size of that grid (never while drawing), and kept under its own key.
    const ArtBounds b = size == ArtSize::Grid ? ArtBounds{245, 245} : artBounds(size);
    const int fit = size == ArtSize::Grid && patsgui::compactDisplay() ? artBounds(ArtSize::Grid).width : 0;
    const std::string path = context_.icons.pathFor(id);
    if (path.empty()) return Art();
    return artFor("sys|" + id + "|" + std::to_string(fit ? fit : b.width), {path}, b.width, b.height, false, fit);
}

// ---- games

int AppLibraryAdapter::gameCount(const SystemId &id, Works filter) {
    if (const std::vector<Item> *items = itemsFor(id, filter)) return int(items->size());
    const GameSystem *sys = system(id);
    if (!sys) return 0;
    const auto count = counts_.find(sys->name);
    if (count != counts_.end()) return count->second;
    return int(context_.library.gamesOf(*sys, organize()).size());
}

std::vector<GameInfo> AppLibraryAdapter::games(const SystemId &id, int offset, int count, Works filter) {
    std::vector<GameInfo> out;
    if (const std::vector<Item> *items = itemsFor(id, filter)) {
        const int end = std::min(int(items->size()), offset + count);
        for (int i = std::max(0, offset); i < end; ++i) {
            const Item &item = (*items)[size_t(i)];
            out.push_back(info(context_.library.systems()[item.system], gameAt(item)));
        }
        return out;
    }
    const GameSystem *sys = system(id);
    if (!sys) return out;
    const std::vector<Game> &all = context_.library.gamesOf(*sys, organize());
    const int end = std::min(int(all.size()), offset + count);
    for (int i = std::max(0, offset); i < end; ++i) out.push_back(info(*sys, all[size_t(i)]));
    return out;
}

int AppLibraryAdapter::jumpLetter(const SystemId &id, int fromIndex, int direction, Works filter) {
    if (const std::vector<Item> *items = itemsFor(id, filter))
        return Alphabet::jump(fromIndex, int(items->size()), direction, [&](int i) -> const std::string & {
            return gameAt((*items)[size_t(i)]).name;
        });
    const GameSystem *sys = system(id);
    if (!sys) return fromIndex;
    const std::vector<Game> &all = context_.library.gamesOf(*sys, organize());
    return Alphabet::jump(fromIndex, int(all.size()), direction,
                          [&all](int i) -> const std::string & { return all[size_t(i)].name; });
}

// Tiles and the list's detail panel: Settings > Interface > "Show box art" off shows no cover (Classic: GamesScreen,
// HomeScreen). "Load small boxarts in grid-view" on loads the prepared small image for a Grid tile (Classic:
// artworkVariantFor: Grid -> Small); the Home row (ArtSize::Home) and the detail size are not affected.
Art AppLibraryAdapter::gameArt(const GameRef &ref, ArtSize size, bool priority) {
    if (!context_.preferences.showBoxArt()) return Art();
    if (size == ArtSize::Grid && (patsgui::compactDisplay() || context_.preferences.loadSmallBoxartsInGridView())) size = ArtSize::Small;
    return coverArt(ref, size, priority);
}

// The cover at the size of the detail panel's picture slot (Classic: GamesScreen::renderDetail asks the image cache
// for artArea.w x artArea.h), gated by "Show box art".
Art AppLibraryAdapter::gameArtFit(const GameRef &ref, int width, int height, bool priority, bool large) {
    if (!context_.preferences.showBoxArt() || width <= 0 || height <= 0) return Art();
    const GameSystem *sys = system(ref.system);
    if (!sys) return Art();
    // Compact display (CRT): the smaller prepared version, the "grid" cover (245 px), instead of the 689 x 624 detail cover that would be
    // loaded in full and scaled down; the cover is never enlarged, so it may be smaller than the slot.
    const bool small = compactDisplay() && !large;   // large: the Sliding view's focused cover, the detail cover scaled down to the box (one per focus)
    if (small) {
        const ArtBounds b = {245, 245};
        width = std::min(width, b.width);
        height = std::min(height, b.height);
    }
    const std::string key = std::string(small ? "gamefitc|" : "gamefit|") + ref.system + "|" + ref.id + "|" + std::to_string(width) + "x" + std::to_string(height);
    return artFor(key, coverCandidates(*sys, ref.id, variantFor(small ? ArtSize::Grid : ArtSize::Detail)), width, height, priority);
}

// The game's "-BG" picture, for the faint backdrop of the List view's detail panel (Classic drew it there until 0.7.0). Loaded at the size given.
Art AppLibraryAdapter::gameBackground(const GameRef &ref, int width, int height) {
    if (!context_.preferences.showBoxArt() || width <= 0 || height <= 0) return Art();
    const GameSystem *sys = system(ref.system);
    if (!sys) return Art();
    const Game game = ::GameLibrary::makeGame(*sys, ref.id, ArtworkVariant::Detail);
    return artFor("bg|" + ref.system + "|" + ref.id + "|" + std::to_string(width) + "x" + std::to_string(height),
                  game.backgroundCandidates, width, height, false);
}

// The Game options panel ignores "Show box art" (Classic: App::openGameActions requests the cover directly).
Art AppLibraryAdapter::gameOptionsArt(const GameRef &ref, ArtSize size, bool priority) { return coverArt(ref, size, priority); }

Art AppLibraryAdapter::coverArt(const GameRef &ref, ArtSize size, bool priority) {
    const GameSystem *sys = system(ref.system);
    if (!sys) return Art();
    const ArtBounds b = artBounds(size);
    const std::string key = "game|" + ref.system + "|" + ref.id + "|" + std::to_string(b.width);
    const auto have = converted_.find(key);
    if (have != converted_.end()) {
        Art art;
        art.image = have->second;
        return art;
    }
    return artFor(key, coverCandidates(*sys, ref.id, variantFor(size)), b.width, b.height, priority);
}

std::vector<std::string> AppLibraryAdapter::coverCandidates(const GameSystem &sys, const std::string &path, ArtworkVariant variant) {
    std::vector<std::string> files = {path};
    if (const Game *group = groupFor(sys, path)) {
        std::vector<Game::Variant> versions = group->versions;
        if (!regions::artFromFile()) {   // the cover of the region that comes first, of whichever file has one
            std::string own;
            for (const Game::Variant &v : versions) if (v.path == path) own = v.label;
            versions.erase(std::remove_if(versions.begin(), versions.end(), [&](const Game::Variant &v) { return v.path == path; }), versions.end());
            versions.insert(versions.begin(), {path, own});
            std::stable_sort(versions.begin(), versions.end(), [](const Game::Variant &a, const Game::Variant &b) { return versionRank(a.label) < versionRank(b.label); });
            files.clear();
        }
        for (const Game::Variant &version : versions)
            if (files.empty() || version.path != path) files.push_back(version.path);
    }
    std::vector<std::string> out;
    for (const std::string &file : files) {
        const Game game = ::GameLibrary::makeGame(sys, file, variant);
        out.insert(out.end(), game.boxartCandidates.begin(), game.boxartCandidates.end());
    }
    return out;
}

ui::ImagePtr AppLibraryAdapter::convert(const Image &image) { return toUiImage(image); }

Art AppLibraryAdapter::artFor(const std::string &key, const std::vector<std::string> &candidates, int w, int h,
                              bool priority, int fit) {
    Art art;
    // The console icons (about 60, small) stay for good: browsing covers must never push them out, or the Consoles tab
    // would decode them again behind the cover queue. Covers are kept up to a limit and dropped as a whole when it is hit.
    const bool systemIcon = key.compare(0, 4, "sys|") == 0;
    auto &store = systemIcon ? systemIcons_ : converted_;
    const auto have = store.find(key);
    if (have != store.end()) {
        art.image = have->second;
        return art;
    }
    if (candidates.empty()) return art;
    const ImagePtr image = context_.images.requestAsyncCandidates(candidates, w, h, priority);
    if (image && image->valid()) {
        // Full: dropped as a whole, but only at the start of the next update(), never here. This runs while a frame is drawn, and the frame
        // keeps a pointer to every image it drew until it is committed (RetainedFrame): clearing now freed covers the same frame still
        // had to paint, which crashed in Canvas::drawImage after a long run through the list.
        if (!systemIcon && converted_.size() >= kMaxConverted) convertedFull_ = true;
        if (fit > 0 && (image->width() > fit || image->height() > fit)) {   // once, at load: the prepared file is larger than this mode's cell
            const int sw = image->width() >= image->height() ? fit : std::max(1, image->width() * fit / image->height());
            const int sh = image->width() >= image->height() ? std::max(1, image->height() * fit / image->width()) : fit;
            if (ImagePtr small = image->scaledTo(sw, sh)) art.image = convert(*small);
            else art.image = convert(*image);
        } else {
            art.image = convert(*image);
        }
        store[key] = art.image;
        return art;
    }
    art.loading = context_.images.isPendingCandidates(candidates, w, h);
    return art;
}

// ---- favorites and recents
//
// The three lists are ports of the Classic code, each with its own rules (they differ, and the differences are kept):
//   Home's "Recently played"  HomeScreen::refresh(): newest first, a game with versions once (the first, newest entry
//                             wins), titled and launched by its group when "Organize game versions" is on, by the file
//                             when it is off; no check that the file exists.
//   Home's "Favorites"        HomeScreen::refresh(): the same grouping; an entry with an empty or unknown system is not
//                             shown; no check that the file exists; sorted by title.
//   The Favorites tab         GamesScreen::reload() in favorites mode: with organizing on, the groups of the library that
//                             hold a favorite path (a deleted file is not in the library, so it is not listed); off, every
//                             stored path once, by its file name; sorted by title.

// The group (Game with versions) of a path, as Classic's Home looks it up: the path is the group's own or one of its
// versions. Only while organizing is on; the index is built once per system and dropped with the other caches.
const Game *AppLibraryAdapter::groupFor(const GameSystem &sys, const std::string &path) {
    if (!organize()) return nullptr;
    const std::vector<Game> &games = context_.library.gamesOf(sys, true);
    auto have = groupIndex_.find(sys.name);
    if (have == groupIndex_.end()) {
        std::unordered_map<std::string, size_t> index;
        index.reserve(games.size());
        for (size_t i = 0; i < games.size(); ++i) {
            index.emplace(games[i].path, i);   // emplace: the first group that owns a path keeps it, like Classic's scan
            for (const Game::Variant &version : games[i].versions) index.emplace(version.path, i);
        }
        have = groupIndex_.emplace(sys.name, std::move(index)).first;
    }
    const auto found = have->second.find(path);
    return found != have->second.end() && found->second < games.size() ? &games[found->second] : nullptr;
}

// One tile of Home's lists (Classic: homeGame() + the group's path): the group's name and path when there is a group. Else the title the
// list stored with the entry (a file that is gone or lies outside the game folders is not in the library), and the file's name only without one.
GameInfo AppLibraryAdapter::homeInfo(const GameSystem &sys, const std::string &path, const Game *group, const std::string &stored) {
    if (group) return info(sys, *group);   // title, favorite (own path or any version) and versionCount of the group
    GameInfo g;
    g.ref = {sys.name, path};
    g.title = stored.empty() ? ::GameLibrary::nameFor(sys, path) : stored;
    g.systemName = sys.name;
    g.favorite = context_.favorites.contains(path);
    fillArcade(g, path);
    return g;
}

// The Favorites tab's rule for any stored list (favorites.txt or a user playlist): see the comment above.
std::vector<GameInfo> AppLibraryAdapter::resolveStored(const std::vector<FavoriteEntry> &entries) {
    std::vector<GameInfo> out;
    // Classic: the stored paths by their system field (an empty or unknown one is skipped), then per system.
    std::map<std::string, std::set<std::string>> byProfile;
    for (const FavoriteEntry &entry : entries) byProfile[entry.system].insert(entry.path);
    for (const auto &bucket : byProfile) {
        const GameSystem *sys = context_.library.findSystem(bucket.first);
        if (!sys) continue;
        if (organize()) {
            std::set<const Game *> groups;
            std::vector<const Game *> found;
            for (const std::string &path : bucket.second)
                if (const Game *group = groupFor(*sys, path))
                    if (groups.insert(group).second) found.push_back(group);
            for (const Game *group : found) out.push_back(info(*sys, *group));
        } else {
            for (const std::string &path : bucket.second)
                if (!::GameLibrary::isSystemFile(*sys, path)) out.push_back(homeInfo(*sys, path, nullptr, std::string()));
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const GameInfo &a, const GameInfo &b) {
        return strcasecmp(a.title.c_str(), b.title.c_str()) < 0;
    });
    return out;
}

std::vector<GameInfo> AppLibraryAdapter::favorites() { return resolveStored(context_.favorites.entries()); }

std::vector<GameInfo> AppLibraryAdapter::homeFavorites() {
    std::vector<GameInfo> out;
    std::set<std::string> seen;
    for (const FavoriteEntry &entry : context_.favorites.entries()) {
        const GameSystem *sys = context_.library.findSystem(entry.system);
        if (!sys || ::GameLibrary::isSystemFile(*sys, entry.path)) continue;
        const Game *group = groupFor(*sys, entry.path);
        if (group && !seen.insert(sys->name + "\t" + group->name).second) continue;
        out.push_back(homeInfo(*sys, entry.path, group, entry.name));
    }
    std::stable_sort(out.begin(), out.end(), [](const GameInfo &a, const GameInfo &b) {
        return strcasecmp(a.title.c_str(), b.title.c_str()) < 0;
    });
    return out;
}

std::vector<GameInfo> AppLibraryAdapter::recents() {
    std::vector<GameInfo> out;
    std::set<std::string> seen;
    for (const HistoryEntry &entry : context_.history.entries()) {
        const GameSystem *sys = entry.system.empty() ? context_.library.systemForPath(entry.path)
                                                      : context_.library.findSystem(entry.system);
        if (!sys || ::GameLibrary::isSystemFile(*sys, entry.path)) continue;
        const Game *group = groupFor(*sys, entry.path);
        if (group && !seen.insert(sys->name + "\t" + group->name).second) continue;   // one tile per game, the newest entry
        out.push_back(homeInfo(*sys, entry.path, group, entry.name));
    }
    return out;
}

bool AppLibraryAdapter::toggleFavorite(const GameRef &ref) {
    const GameSystem *sys = system(ref.system);
    if (!sys) return false;
    const Game *game = findGame(*sys, ref.id);
    const std::string name = game ? game->name : ::GameLibrary::nameFor(*sys, ref.id);
    bool was = context_.favorites.contains(ref.id);
    if (game) was = isFavoriteGame(context_.favorites, *game);
    // Like the Classic lists: removing clears the title's path and every version; adding marks the path.
    if (was && game && !game->versions.empty()) {
        if (context_.favorites.contains(game->path)) context_.favorites.toggle(sys->name, game->path, name);
        for (const Game::Variant &version : game->versions)
            if (context_.favorites.contains(version.path)) context_.favorites.toggle(sys->name, version.path, name);
    } else {
        context_.favorites.toggle(sys->name, ref.id, name);
    }
    listGames_.clear();   // the star of a tile in a user list's cached games
    ++revision_;
    return !was;
}

// ---- Game playlists
//
// Favorites (favorites.txt) and Recently played (the history) are the built-in lists; the user's lists are `Playlists` in the
// Context. A user list's games are resolved by the Favorites tab's rule, once per change, and kept in listGames_ (dropped with
// the other caches and when the list changes): the tab, the tiles' counts and the search work on that vector.

namespace {
constexpr const char *kBuiltinIcon[2] = {"star", "clock-history"};

patsgui::PlaylistResult playlistResult(Playlists::Result r) {
    using P = patsgui::PlaylistResult;
    switch (r) {
        case Playlists::Result::Ok: return P::Ok;
        case Playlists::Result::Empty: return P::Empty;
        case Playlists::Result::TooLong: return P::TooLong;
        case Playlists::Result::Exists: return P::Exists;
        case Playlists::Result::Reserved: return P::Reserved;
        case Playlists::Result::BadIcon: return P::BadIcon;
        case Playlists::Result::NotFound: return P::NotFound;
        case Playlists::Result::Duplicate: return P::Duplicate;
        case Playlists::Result::WriteFailed: return P::WriteFailed;
    }
    return P::NotFound;
}
}  // namespace

// The stored paths of a game: the file of the ref and every version of its title.
std::vector<std::string> AppLibraryAdapter::pathsOfGame(const GameRef &ref) {
    std::vector<std::string> paths{ref.id};
    if (const GameSystem *sys = system(ref.system))
        if (const Game *game = findGame(*sys, ref.id)) {
            paths.push_back(game->path);
            for (const Game::Variant &version : game->versions) paths.push_back(version.path);
        }
    return paths;
}

const std::vector<GameInfo> &AppLibraryAdapter::userListGames(const Playlists::List &list) {
    auto have = listGames_.find(list.id);
    if (have == listGames_.end() || have->second.first != context_.playlists.generation()) {
        // Another list changed: only this one is rebuilt when it is asked for again (the generation is per store, so all rebuild once).
        auto &slot = listGames_[list.id];
        slot.first = context_.playlists.generation();
        slot.second = resolveStored(list.entries);
        have = listGames_.find(list.id);
    }
    return have->second.second;
}

std::vector<PlaylistInfo> AppLibraryAdapter::playlists() {
    std::vector<PlaylistInfo> out;
    out.push_back({kFavoritesList, "Favorites", kBuiltinIcon[0], true, int(favorites().size())});
    out.push_back({kRecentList, "Recently played", kBuiltinIcon[1], true, int(recents().size())});
    for (const Playlists::List &list : context_.playlists.lists())
        out.push_back({list.id, list.name, list.icon, false, int(userListGames(list).size())});
    return out;
}

std::vector<GameInfo> AppLibraryAdapter::playlistGames(const std::string &list) {
    if (list == kFavoritesList) return favorites();
    if (list == kRecentList) return recents();
    if (const Playlists::List *l = context_.playlists.find(list)) return userListGames(*l);
    return {};
}

std::vector<std::string> AppLibraryAdapter::playlistsWithGame(const GameRef &ref) {
    std::vector<std::string> out;
    const GameSystem *sys = system(ref.system);
    const Game *game = sys ? findGame(*sys, ref.id) : nullptr;
    if (game ? isFavoriteGame(context_.favorites, *game) : context_.favorites.contains(ref.id)) out.push_back(kFavoritesList);
    const std::vector<std::string> paths = pathsOfGame(ref);
    for (const Playlists::List &list : context_.playlists.lists())
        for (const std::string &path : paths)
            if (list.paths.count(path)) { out.push_back(list.id); break; }
    return out;
}

PlaylistResult AppLibraryAdapter::addToPlaylist(const GameRef &ref, const std::string &list) {
    if (list == kRecentList) return PlaylistResult::Reserved;
    if (list == kFavoritesList) {
        const GameSystem *sys = system(ref.system);
        if (!sys) return PlaylistResult::NotFound;
        const Game *game = findGame(*sys, ref.id);
        if (game ? isFavoriteGame(context_.favorites, *game) : context_.favorites.contains(ref.id)) return PlaylistResult::Duplicate;
        toggleFavorite(ref);
        return PlaylistResult::Ok;
    }
    const GameSystem *sys = system(ref.system);
    if (!sys) return PlaylistResult::NotFound;
    if (!context_.playlists.find(list)) return PlaylistResult::NotFound;
    const std::vector<std::string> paths = pathsOfGame(ref);
    for (const std::string &path : paths)
        if (context_.playlists.contains(list, path)) return PlaylistResult::Duplicate;
    const Game *game = findGame(*sys, ref.id);
    const Playlists::Result r = context_.playlists.add(list, sys->name, ref.id, game ? game->name : ::GameLibrary::nameFor(*sys, ref.id));
    if (r == Playlists::Result::Ok) ++revision_;
    return playlistResult(r);
}

PlaylistResult AppLibraryAdapter::removeFromPlaylist(const GameRef &ref, const std::string &list) {
    if (list == kRecentList) { removeRecent(ref); return PlaylistResult::Ok; }
    if (list == kFavoritesList) {
        const GameSystem *sys = system(ref.system);
        const Game *game = sys ? findGame(*sys, ref.id) : nullptr;
        if (game ? isFavoriteGame(context_.favorites, *game) : context_.favorites.contains(ref.id)) toggleFavorite(ref);
        return PlaylistResult::Ok;
    }
    const Playlists::Result r = context_.playlists.removePaths(list, pathsOfGame(ref));
    if (r == Playlists::Result::Ok) ++revision_;
    return playlistResult(r);
}

PlaylistResult AppLibraryAdapter::checkPlaylistName(const std::string &name, std::string &clean, const std::string &ignoreList) {
    return playlistResult(context_.playlists.checkName(name, clean, ignoreList));
}

PlaylistResult AppLibraryAdapter::createPlaylist(const std::string &name, const std::string &icon, std::string &idOut) {
    const Playlists::Result r = context_.playlists.create(name, icon, idOut);
    if (r == Playlists::Result::Ok) ++revision_;
    return playlistResult(r);
}

PlaylistResult AppLibraryAdapter::renamePlaylist(const std::string &list, const std::string &name) {
    const Playlists::Result r = context_.playlists.rename(list, name);
    if (r == Playlists::Result::Ok) ++revision_;
    return playlistResult(r);
}

PlaylistResult AppLibraryAdapter::setPlaylistIcon(const std::string &list, const std::string &icon) {
    const Playlists::Result r = context_.playlists.setIcon(list, icon);
    DebugLog::info("playlists: icon of list " + list + " set to " + icon + (r == Playlists::Result::Ok ? "" : " (failed)"));
    if (r == Playlists::Result::Ok) ++revision_;
    return playlistResult(r);
}

PlaylistResult AppLibraryAdapter::deletePlaylist(const std::string &list) {
    const Playlists::Result r = context_.playlists.remove(list);
    if (r == Playlists::Result::Ok) { listGames_.erase(list); ++revision_; }
    return playlistResult(r);
}

// The views as the new GUI numbers them: 0 Grid, 1 Small grid, 2 List, 3 Sliding.
namespace {
int viewNumber(GameView view) {
    return view == GameView::Grid ? 0 : view == GameView::BoxartSmall ? 1 : view == GameView::Sliding ? 3 : 2;
}
GameView viewOfNumber(int number) {
    return number == 0 ? GameView::Grid : number == 1 ? GameView::BoxartSmall : number == 3 ? GameView::Sliding : GameView::List;
}
}  // namespace

// ---- Favorites tab: the view, as the Classic Favorites tab remembers it.
int AppLibraryAdapter::favoritesView() {
    const Preferences &prefs = context_.preferences;
    const GameView view = gameViewFromName(prefs.defaultView() == "individual" ? prefs.favoritesView()
                                                                             : prefs.defaultView());
    return viewNumber(view);
}

void AppLibraryAdapter::setFavoritesView(int view) {
    if (context_.preferences.defaultView() != "individual") return;   // a global default is not overridden
    const GameView v = viewOfNumber(view);
    context_.preferences.setFavoritesView(nameForGameView(v));
}

int AppLibraryAdapter::homeView() {
    const Preferences &prefs = context_.preferences;
    const GameView view = gameViewFromName(prefs.defaultView() == "individual" ? prefs.homeView() : prefs.defaultView());
    return viewNumber(view);
}

void AppLibraryAdapter::setHomeView(int view) {
    if (context_.preferences.defaultView() != "individual") return;   // a global default is not overridden
    const GameView v = viewOfNumber(view);
    context_.preferences.setHomeView(nameForGameView(v));
}

bool AppLibraryAdapter::viewsIndividual() { return context_.preferences.defaultView() == "individual"; }

int AppLibraryAdapter::gamesView(bool oneSystem) {
    const Preferences &prefs = context_.preferences;
    const GameView view = gameViewFromName(prefs.defaultView() == "individual"
                                               ? (oneSystem ? prefs.consolesView() : prefs.gamesView())
                                               : prefs.defaultView());
    return viewNumber(view);
}

// The Arcade list (Classic: App::init / cycleDefaultView): the global view; Grid when the setting is Individual.
int AppLibraryAdapter::arcadeView() {
    const GameView view = gameViewFromName(context_.preferences.defaultView());   // "individual" is not a view: Grid
    return viewNumber(view);
}

void AppLibraryAdapter::setGamesView(bool oneSystem, int view) {
    if (context_.preferences.defaultView() != "individual") return;   // a global default is not overridden
    const GameView v = viewOfNumber(view);
    if (oneSystem) context_.preferences.setConsolesView(nameForGameView(v));
    else context_.preferences.setGamesView(nameForGameView(v));
}

// A lookup that has run this long ends as "none found" in the panel (the worker may still finish; if it
// does, the pictures appear then). The service's own steps are bounded, this is the backstop.
bool AppLibraryAdapter::screenshotTimedOut() const {
    return std::chrono::steady_clock::now() - screenshotStarted_ > std::chrono::seconds(120);
}

// The game's own background picture stands in as the one thumbnail, but only when its file can actually be
// shown (on screen or being loaded): the candidate paths are composed, not checked.
bool AppLibraryAdapter::backgroundShot(const Game &game, const GameRef &ref) {
    if (game.backgroundCandidates.empty()) return false;
    const ArtBounds b = artBounds(ArtSize::Grid);
    const Art a = artFor("shot|" + ref.system + "|" + ref.id + "|bg|" + std::to_string(b.width),
                         game.backgroundCandidates, b.width, b.height, false);
    return a.image || a.loading;
}

// ---- A different box art for one game (BoxartChooser)

bool AppLibraryAdapter::canChooseBoxart(const GameRef &ref) {
    BoxartChooser *chooser = context_.boxartChooser;
    const GameSystem *sys = system(ref.system);
    if (!chooser || !sys || sys->dbKey.empty() || ref.id.empty()) return false;
    // Asked at every frame the panel draws: the answer reads the ScreenScraper settings file, so it is kept for a few seconds.
    const auto now = std::chrono::steady_clock::now();
    BoxartUsable &known = boxartUsable_[sys->dbKey];
    if (known.at == std::chrono::steady_clock::time_point() || now - known.at > std::chrono::seconds(5)) {
        known.usable = chooser->usable(sys->dbKey);
        known.at = now;
    }
    return known.usable;
}

// "<dir>/media/<name>": the cover's files are named after it. Empty when the game has no place for one.
std::string AppLibraryAdapter::coverBase(const GameSystem &sys, const std::string &path) {
    const Game game = ::GameLibrary::makeGame(sys, path, ArtworkVariant::Full);
    if (game.boxartCandidates.empty()) return std::string();
    std::string base = game.boxartCandidates.front();
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".jpg") == 0) base.resize(base.size() - 4);
    return base;
}

// A game's cover files changed on the card: the pictures of that game on screen and in the caches are the old ones.
void AppLibraryAdapter::coverChanged(const std::string &systemName, const std::string &path) {
    if (const GameSystem *sys = system(systemName)) {
        const ArtworkVariant variants[] = {ArtworkVariant::Full, ArtworkVariant::Home, ArtworkVariant::Grid, ArtworkVariant::Small,
                                           ArtworkVariant::Detail, ArtworkVariant::Arcade};
        for (ArtworkVariant v : variants) context_.images.invalidateCandidates(coverCandidates(*sys, path, v));
    }
    convertedFull_ = true;   // the converted covers are dropped at the start of the next update, between two frames
    ++revision_;
}

bool AppLibraryAdapter::setBoxartFromFile(const GameRef &ref, const std::string &file, const std::string &source, const std::string &region, bool chosen) {
    const GameSystem *sys = system(ref.system);
    if (!sys) return false;
    const std::string base = coverBase(*sys, ref.id);
    if (base.empty() || !BoxartChooser::storeFile(file, base, ref.id, source, region, chosen)) return false;
    coverChanged(ref.system, ref.id);
    return true;
}

std::string AppLibraryAdapter::arcadeRomName(const std::string &mraPath) const {
    ArcadeEntry entry;
    std::string zip;
    if (MraFile::parse(mraPath, entry))
        for (const ArcadeRomBlock &block : entry.romBlocks)
            if (!block.zip.empty()) { zip = block.zip; break; }
    zip = zip.substr(0, zip.find('|'));
    const size_t slash = zip.find_last_of('/');
    return slash == std::string::npos ? zip : zip.substr(slash + 1);
}

bool AppLibraryAdapter::refreshTarget(const std::string &systemName, const std::string &path, RefreshTarget &out) {
    const GameSystem *sys = system(systemName);
    const Game *game = sys ? findGame(*sys, path) : nullptr;
    if (!game) return false;
    out.systemKey = sys->dbKey;
    out.gamePath = game->path;
    out.name = game->name;
    const std::string key = sys->dbKey.empty() ? sys->name : sys->dbKey;
    out.infoKey = out.screenshotKey = gameScreenshotKey(key, game->fileName());
    if (sys->isArcade) out.romName = arcadeRomName(game->path);
    std::vector<std::string> paths{game->path};
    for (const Game::Variant &version : game->versions) paths.push_back(version.path);
    for (const std::string &file : paths)
        for (const std::string &candidate : coverCandidates(*sys, file, ArtworkVariant::Full))
            if (access(candidate.c_str(), R_OK) == 0) out.hasCover = true;
    return true;
}

bool AppLibraryAdapter::setScreenshotsFromFiles(const RefreshTarget &target, const std::vector<std::string> &files) {
    if (!GameScreenshotService::store(target.screenshotKey, files)) return false;
    std::vector<std::string> stored;
    for (int i = 1; i <= 4; ++i)
        stored.push_back(std::string(MISTER_PAT_ROOT) + "/game-screenshots/" + target.screenshotKey + "/screenshot-" + std::to_string(i) + ".jpg");
    context_.images.invalidateCandidates(stored);
    if (screenshots_) screenshots_->forget();
    screenshotKey_.clear();
    convertedFull_ = true;
    ++revision_;
    return true;
}

void AppLibraryAdapter::startBoxartSearch(const GameRef &ref) {
    BoxartChooser *chooser = context_.boxartChooser;
    const GameSystem *sys = system(ref.system);
    if (!chooser || !sys) return;
    BoxartChooser::Request request;
    request.systemKey = sys->dbKey;
    request.path = ref.id;
    request.title = ::GameLibrary::nameFor(*sys, ref.id);
    request.base = coverBase(*sys, ref.id);
    if (request.base.empty()) return;
    const ScreenScraperService::Reference reference = context_.preview.service().reference(ref.id);
    request.refPlatformId = reference.platformId;
    request.refGameId = reference.gameId;
    request.arcade = sys->isArcade;
    if (sys->isArcade) request.romName = arcadeRomName(ref.id);   // an .mra's name is no game title
    boxartThumbs_.clear();
    boxartSnapshot_ = BoxartChooser::Snapshot();
    boxartGame_ = ref;
    boxartSaving_ = false;
    chooser->resetSave();
    chooser->start(request);
    ++revision_;
}

BoxartSearch AppLibraryAdapter::boxartSearch() {
    BoxartSearch out;
    BoxartChooser *chooser = context_.boxartChooser;
    if (!chooser) return out;
    boxartSnapshot_ = chooser->snapshot();
    switch (boxartSnapshot_.phase) {
        case BoxartChooser::Phase::Idle:      out.phase = BoxartSearch::Phase::Idle; break;
        case BoxartChooser::Phase::Searching: out.phase = BoxartSearch::Phase::Searching; break;
        case BoxartChooser::Phase::Ready:     out.phase = BoxartSearch::Phase::Ready; break;
        case BoxartChooser::Phase::Failed:    out.phase = BoxartSearch::Phase::Failed; break;
    }
    for (const BoxartChooser::Candidate &c : boxartSnapshot_.candidates) {
        BoxartCandidate candidate;
        candidate.id = c.id;
        candidate.source = c.source;
        candidate.note = c.note;
        out.candidates.push_back(candidate);
    }
    for (const BoxartChooser::Snapshot::SourceState &s : boxartSnapshot_.sources) {
        BoxartSourceResult r;
        r.name = s.name;
        r.done = s.done;
        r.problem = s.problem;
        for (const BoxartChooser::Candidate &c : boxartSnapshot_.candidates)
            if (c.source == s.name) ++r.found;
        out.sources.push_back(r);
    }
    out.error = boxartSnapshot_.error;
    return out;
}

void AppLibraryAdapter::endBoxartSearch() {
    if (context_.boxartChooser) context_.boxartChooser->cancel();
    boxartThumbs_.clear();
    boxartSnapshot_ = BoxartChooser::Snapshot();
}

Art AppLibraryAdapter::boxartCandidateArt(const std::string &id) {
    Art art;
    const auto have = boxartThumbs_.find(id);
    if (have != boxartThumbs_.end()) { art.image = have->second; return art; }
    for (const BoxartChooser::Candidate &c : boxartSnapshot_.candidates) {
        if (c.id != id) continue;
        if (c.thumb && c.thumb->valid()) {
            art.image = convert(*c.thumb);
            boxartThumbs_[id] = art.image;
        }
        break;
    }
    return art;
}

void AppLibraryAdapter::chooseBoxart(const GameRef &ref, const std::string &id) {
    BoxartChooser *chooser = context_.boxartChooser;
    if (!chooser) return;
    boxartGame_ = ref;
    boxartSaving_ = true;
    chooser->choose(id);
    ++revision_;
}

BoxartSave AppLibraryAdapter::boxartSave() {
    BoxartChooser *chooser = context_.boxartChooser;
    if (!chooser || !boxartSaving_) return BoxartSave::Idle;
    switch (chooser->saveState()) {
        case BoxartChooser::Save::Saving: return BoxartSave::Saving;
        case BoxartChooser::Save::Done:   return BoxartSave::Done;
        case BoxartChooser::Save::Failed: return BoxartSave::Failed;
        case BoxartChooser::Save::Idle:   break;
    }
    return BoxartSave::Idle;
}

ScreenshotState AppLibraryAdapter::gameScreenshots(const GameRef &ref) {
    ScreenshotState state;
    const GameSystem *sys = system(ref.system);
    if (!sys) return state;
    const std::string key = ref.system + "|" + ref.id;
    if (!screenshots_) {
        if (context_.gameScreenshots) screenshots_ = context_.gameScreenshots;
        else { ownScreenshots_.reset(new GameScreenshotService(context_.theGamesDB)); screenshots_ = ownScreenshots_.get(); }
    }
    const Game game = ::GameLibrary::makeGame(*sys, ref.id, ArtworkVariant::Detail);
    if (key != screenshotKey_) {
        screenshotKey_ = key;
        screenshotStarted_ = std::chrono::steady_clock::now();
        screenshotTimeoutSeen_ = false;
        const Game *named = findGame(*sys, ref.id);
        screenshots_->request(sys->dbKey.empty() ? sys->name : sys->dbKey, named ? named->fileName() : game.name,
                              game.backgroundCandidates, ref.id);
    }
    const GameScreenshotService::Snapshot snap = screenshots_->snapshot();
    // Like the Classic panel: the looked-up pictures when there are some; until then (and when the lookup
    // finds none) the game's own background picture, if it has one, as the only thumbnail.
    if (snap.state == GameScreenshotService::State::Ready && !snap.screenshots.empty()) {
        state.phase = ScreenshotState::Phase::Ready;
        state.count = int(snap.screenshots.size());
    } else if (backgroundShot(game, ref)) {
        state.phase = ScreenshotState::Phase::Ready;
        state.count = 1;
    } else if (snap.state == GameScreenshotService::State::Searching && !screenshotTimedOut()) {
        state.phase = ScreenshotState::Phase::Searching;
    } else {
        // Missing, Ready with nothing, a lookup that ran too long, or no lookup at all: "none found", never "loading".
        state.phase = ScreenshotState::Phase::Missing;
    }
    return state;
}

Art AppLibraryAdapter::gameScreenshot(const GameRef &ref, int index, ArtSize size, bool priority) {
    if (!screenshots_ || ref.system + "|" + ref.id != screenshotKey_) return Art();
    const GameScreenshotService::Snapshot snap = screenshots_->snapshot();
    const ArtBounds b = artBounds(size);
    if (snap.state != GameScreenshotService::State::Ready || snap.screenshots.empty()) {
        const GameSystem *sys = system(ref.system);
        if (!sys || index != 0) return Art();
        const Game game = ::GameLibrary::makeGame(*sys, ref.id, ArtworkVariant::Detail);
        return artFor("shot|" + screenshotKey_ + "|bg|" + std::to_string(b.width), game.backgroundCandidates,
                      b.width, b.height, priority);
    }
    if (index < 0 || index >= int(snap.screenshots.size())) return Art();
    const std::string &path = snap.screenshots[size_t(index)];
    return artFor("shot|" + path + "|" + std::to_string(b.width), {path}, b.width, b.height, priority);
}

void AppLibraryAdapter::focusPreview(const GameRef &ref, int slotWidth, int slotHeight) {
    const GameSystem *sys = system(ref.system);
    if (!sys) return;
    // findGame walks the system's list: do it when the game changes, not every frame.
    const std::string key = ref.system + "|" + ref.id;
    if (key != previewKey_) {
        const Game *game = findGame(*sys, ref.id);
        previewKey_ = key;
        previewGame_ = game ? *game : ::GameLibrary::makeGame(*sys, ref.id, ArtworkVariant::Detail);
    }
    context_.preview.setSlotSize(slotWidth, slotHeight);
    context_.preview.focus(sys, &previewGame_);
}

PreviewState AppLibraryAdapter::preview() {
    PreviewState state;
    state.status = context_.preview.statusText();
    state.playing = context_.preview.videoPlaying() && previewImage_;
    return state;
}

// Classic (HomeScreen::removeRecent): the tile's path and every version of its game.
void AppLibraryAdapter::removeRecent(const GameRef &ref) {
    std::vector<std::string> paths{ref.id};
    if (const GameSystem *sys = system(ref.system))
        if (const Game *group = groupFor(*sys, ref.id))
            for (const Game::Variant &version : group->versions) paths.push_back(version.path);
    if (context_.history.forget(paths)) ++revision_;
}

// ---- search

void AppLibraryAdapter::setSearch(const std::string &query, const SystemId &scope, int owner) {
    ++revision_;
    if (query.empty()) { searches_.erase(owner); return; }
    SearchSlot &slot = searches_[owner];
    slot = SearchSlot();
    slot.state.query = query;
    for (const GameSystem &sys : context_.library.systems()) {
        // Classic's search does not look at the hidden list (Manage Consoles only hides consoles in the Consoles tab).
        if (!context_.library.hasGames(sys)) continue;
        if (!scope.empty() && scope != sys.name) continue;
        slot.systems.push_back(sys.name);
    }
    slot.includeSystem = scope.empty();
    slot.state.done = slot.systems.empty();
}

SearchState AppLibraryAdapter::searchState(int owner) {
    const auto it = searches_.find(owner);
    return it == searches_.end() ? SearchState() : it->second.state;
}

// The Classic rule (GameSearch::matches), for a list the tab holds itself.
bool AppLibraryAdapter::matchesSearch(const std::string &title, const std::string &systemName, const std::string &query) {
    // Found by either name of the system: the catalog's and the one shown (SystemNames.h).
    return GameSearch::matches(title, systemName + " " + patsgui::regionalSystemName(systemName), query, true);
}

// One caller's search, a few milliseconds per frame at most (the clock is read every 64 games and after each system), so
// the device stays responsive however many callers search or however large the library is.
//
// Classic has no cap: it shows every match, sorted by title. The tabs show at most kMaxSearchResults, so the slot walks
// ALL games (a cheap word match each) and keeps only the first 500 in title order (a sorted list that a better match
// pushes the last one out of), plus the number of matches. The pictures and flags (info()) are made only for the 500 kept,
// and only when the list changed. `more` says that matches beyond the 500 exist ("500+"); the result is final when done.
void AppLibraryAdapter::stepSearch() {
    for (auto &entry : searches_) {
        if (entry.second.state.done) continue;
        stepSearchSlot(entry.second);
        return;   // one slot per frame
    }
}

void AppLibraryAdapter::stepSearchSlot(SearchSlot &slot) {
    SearchState &search = slot.state;
    constexpr size_t kMax = size_t(SearchState::kMaxSearchResults);
    const auto start = std::chrono::steady_clock::now();
    const auto overBudget = [&start] { return std::chrono::steady_clock::now() - start > std::chrono::milliseconds(4); };
    const auto before = [](const SearchSlot::Kept &a, const SearchSlot::Kept &b) {
        return strcasecmp(a.title.c_str(), b.title.c_str()) < 0;
    };
    bool changed = false, yielded = false;
    unsigned visited = 0;
    while (!yielded && slot.system < slot.systems.size()) {
        const GameSystem *sys = system(slot.systems[slot.system]);
        if (!sys) { ++slot.system; slot.index = 0; continue; }
        const std::vector<Game> &all = context_.library.gamesOf(*sys, organize());
        for (; slot.index < all.size(); ++slot.index) {
            const Game &game = all[slot.index];
            const std::string systemName = sys->name + " " + patsgui::regionalSystemName(sys->name);
            if (GameSearch::matches(game.name, systemName, search.query, slot.includeSystem) ||
                std::any_of(game.former.begin(), game.former.end(), [&](const std::string &former) {
                    return GameSearch::matches(former, systemName, search.query, slot.includeSystem);
                })) {
                ++slot.matched;
                // Equal titles keep the order the games were met in (stable), so a tie never pushes an earlier game out.
                if (slot.kept.size() < kMax || strcasecmp(game.name.c_str(), slot.kept.back().title.c_str()) < 0) {
                    SearchSlot::Kept kept{game.name, slot.system, slot.index};
                    slot.kept.insert(std::upper_bound(slot.kept.begin(), slot.kept.end(), kept, before), std::move(kept));
                    if (slot.kept.size() > kMax) slot.kept.pop_back();
                    changed = true;
                }
            }
            if ((++visited & 63) == 0 && overBudget()) { ++slot.index; yielded = true; break; }
        }
        if (yielded) break;
        ++slot.system;
        slot.index = 0;
        if (overBudget()) yielded = true;
    }
    if (slot.matched > kMax && !search.more) { search.more = true; changed = true; }
    if (!yielded) { search.done = true; changed = true; }
    if (!changed) return;
    search.results.clear();
    search.results.reserve(slot.kept.size());
    for (const SearchSlot::Kept &kept : slot.kept) {
        const GameSystem *sys = system(slot.systems[kept.system]);
        const std::vector<Game> &all = context_.library.gamesOf(*sys, organize());
        if (kept.index < all.size()) search.results.push_back(info(*sys, all[kept.index]));
    }
    ++revision_;
}

// ---- one game

GameDetail AppLibraryAdapter::detail(const GameRef &ref) {
    GameDetail d;
    const GameSystem *sys = system(ref.system);
    if (!sys) return d;
    const Game *game = findGame(*sys, ref.id);
    if (!game) {
        d.info.ref = ref;
        d.info.systemName = sys->name;
        d.info.title = ::GameLibrary::nameFor(*sys, ref.id);
        d.info.favorite = context_.favorites.contains(ref.id);
        d.file = baseName(ref.id);
        return d;
    }
    d.info = info(*sys, *game);
    d.file = baseName(game->path);
    d.year = d.info.year;
    {   // what ScreenScraper and TheGamesDB told when the game was looked at, put in with the facts above in the user's order (SourceOrder.h)
        const std::string key = gameScreenshotKey(sys->dbKey.empty() ? sys->name : sys->dbKey, game->fileName());
        GameInfoStore::Info fromSs, fromTgdb;
        GameInfoStore::load(GameInfoStore::directory(), key, GameInfoStore::Source::ScreenScraper, fromSs);
        GameInfoStore::load(GameInfoStore::directory(), key, GameInfoStore::Source::TheGamesDB, fromTgdb);
        const SystemMeta &meta = metaFor(*sys);
        GameMeta libretro, launchBox, screenScraper, theGamesDb, facts;
        gamefacts::Answers answers;
        if (factsOf(meta.libretro, *game, libretro)) answers.libretro = &libretro;
        if (factsOf(meta.launchBox, *game, launchBox)) answers.launchBox = &launchBox;
        screenScraper.developer = fromSs.developer;
        screenScraper.publisher = fromSs.publisher;
        screenScraper.genre = fromSs.genre;
        screenScraper.year = fromSs.year;
        screenScraper.players = fromSs.players;
        screenScraper.rating = fromSs.rating;
        theGamesDb.year = fromTgdb.year;
        theGamesDb.players = fromTgdb.players;
        answers.screenScraper = &screenScraper;
        answers.theGamesDb = &theGamesDb;
        gamefacts::resolve(answers, facts);
        d.developer = facts.developer;
        d.publisher = facts.publisher;
        d.genre = facts.genre;
        if (d.year.empty() || (!fromSs.year.empty() && facts.year == fromSs.year)) d.year = facts.year;   // the arcade check's own year stays
        d.players = facts.players;
        d.rating = facts.rating;
        d.ratingVotes = facts.ratingVotes;
        if (context_.preferences.showDescriptions()) d.overview = GameInfoStore::merged(fromSs, fromTgdb).overview;
    }
    if (const ArcadeEntry *entry = arcadeFor(*game)) d.romFile = entry->romName;
    if (sys->isArcade) d.coreFile = coreFileOf(game->path);
    if (sys->discBased) {
        // A disc game has no ROM versions to pick from but discs: every disc image in the game's folder (in each region's folder when the
        // versions are organized), "Disc 1" first. The disc's own file is the id that gets started.
        d.discBased = true;
        std::vector<std::pair<std::string, std::string>> folders;   // folder, region label
        if (game->versions.empty()) folders.push_back({game->path, std::string()});
        std::vector<Game::Variant> regionFirst = game->versions;
        std::stable_sort(regionFirst.begin(), regionFirst.end(), [](const Game::Variant &a, const Game::Variant &b) { return versionRank(a.label) < versionRank(b.label); });
        for (const Game::Variant &v : regionFirst) folders.push_back({v.path, v.label});
        for (const auto &folder : folders) {
            std::vector<std::string> discs = Launcher::discImages(folder.first);
            if (discs.empty()) discs.push_back(folder.first);   // a game that is a file itself, or a folder that could not be read: as it is
            for (size_t i = 0; i < discs.size(); ++i) {
                // The set's own numbering: "... (Disc 2).cue" or a folder "Disc2"/"Disc 2" holding the files; else the order.
                std::string number = std::to_string(i + 1);
                const std::string where = discs[i].substr(folder.first.size());
                for (const std::string &text : {baseName(discs[i]), where}) {
                    std::string lower = text;
                    for (char &c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
                    const size_t at = lower.find("disc");
                    if (at == std::string::npos) continue;
                    size_t from = at + 4;
                    while (from < lower.size() && lower[from] == ' ') ++from;
                    size_t end = from;
                    while (end < lower.size() && lower[end] >= '0' && lower[end] <= '9') ++end;
                    if (end > from) { number = lower.substr(from, end - from); break; }
                }
                // A folder per disc, grouped by "Organize game versions": its label already says "Disc 1 of 2, USA". Only a folder holding
                // several discs needs the number added.
                std::string label = folder.second;
                if (discs.size() > 1 || label.empty()) label += std::string(label.empty() ? "" : " \xC2\xB7 ") + "Disc " + number;
                d.versions.push_back({discs[i], label, folder.second, std::string(), 0});   // no size: a .cue is a few bytes, the tracks are elsewhere
            }
        }
        return d;
    }
    std::vector<Game::Variant> versions = game->versions;
    {   // Offered by the region order, then releases before betas, then the newest revision. The floppies of one game keep their order.
        std::vector<std::pair<std::string, std::string>> files;
        for (const Game::Variant &v : versions) files.push_back({v.path, v.label});
        if (!sys->isArcade && !isFloppySet(files))
            std::stable_sort(versions.begin(), versions.end(), [](const Game::Variant &a, const Game::Variant &b) { return versionRank(a.label) < versionRank(b.label); });
    }
    for (const Game::Variant &version : versions) {
        std::string label = version.label, date;
        // An arcade game's versions can differ in their core only (the same game in _Arcade and in _Extra): name the core's date
        if (sys->isArcade) {
            date = MraFile::coreDate(coreFileOf(version.path));
            if (!date.empty()) label += std::string(label.empty() ? "" : " \xC2\xB7 ") + "Core " + date;
        }
        long long size = 0;   // the file the version is (for "<zip>/<inner>" the archive); a folder (a disc) has none
        {
            std::string file = version.path;
            const size_t zip = file.find(".zip/");
            if (zip != std::string::npos) file.resize(zip + 4);
            struct stat info {};
            if (::stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode)) size = static_cast<long long>(info.st_size);
        }
        d.versions.push_back({version.path, label, version.label, date, size});
    }
    {
        std::vector<std::pair<std::string, std::string>> files;
        for (const GameVersion &v : d.versions) files.push_back({v.id, v.label});
        d.floppyBased = isFloppySet(files);
    }
    return d;
}

patsgui::RaGameProgress AppLibraryAdapter::gameAchievements(const GameRef &ref, const std::string &versionId) {
    if (!achievements_) return patsgui::RaGameProgress();
    const GameSystem *sys = system(ref.system);
    if (!sys || sys->isArcade || sys->core.empty()) return patsgui::RaGameProgress();
    const std::string path = versionId.empty() ? ref.id : versionId;
    const std::string key = sys->name + "|" + path;
    auto it = romPaths_.find(key);
    if (it == romPaths_.end()) {
        std::string rom = path;
        const Game g = ::GameLibrary::makeGame(*sys, path);
        if (g.isArchive()) {
            const std::string inner = Archive::findRom(path, sys->romExts);
            rom = inner.empty() ? std::string() : path + "/" + inner;   // MiSTer names an archived ROM "<zip>/<inner>"
        }
        it = romPaths_.insert({key, rom}).first;
    }
    if (it->second.empty()) return patsgui::RaGameProgress();
    return achievements_->gameProgress(it->second, sys->core);
}

void AppLibraryAdapter::refreshGameAchievements(const GameRef &ref, const std::string &versionId) {
    gameAchievements(ref, versionId);   // finds the ROM
    const auto it = romPaths_.find(ref.system + "|" + (versionId.empty() ? ref.id : versionId));
    if (achievements_ && it != romPaths_.end() && !it->second.empty()) achievements_->refreshGame(it->second);
}

LaunchResult AppLibraryAdapter::launch(const GameRef &ref, const std::string &versionId) {
    LaunchResult result;
    const GameSystem *sys = system(ref.system);
    if (!sys) { result.error = "The system is not in the library."; return result; }
    Game selected = ::GameLibrary::makeGame(*sys, ref.id);
    bool severalVersions = false;   // a version the user names is remembered for the next plain start (VersionChoice)
    if (const Game *game = findGame(*sys, ref.id)) {
        selected.name = game->name;
        severalVersions = game->versions.size() > 1;
        if (!versionId.empty()) {
            selected.path = versionId;
        } else if (organize() && game->versions.size() > 1) {
            std::string preferred;   // an MSU-1 patched version always comes first (the user's rule), before a remembered choice or a question
            for (const Game::Variant &v : game->versions)
                if (patsgui::isMsuVersion(v.path)) { preferred = v.path; break; }
            if (!preferred.empty()) {
                selected.path = preferred;
            } else {
                std::vector<std::string> candidates;
                for (const Game::Variant &v : game->versions) candidates.push_back(v.path);
                VersionChoice choice;
                choice.load();
                std::string recent = choice.lookup(sys->name, game->name, candidates);   // the version the user chose last, then the last one played
                if (recent.empty()) recent = context_.history.mostRecentVersion(sys->name, game->name, candidates);
                if (recent.empty()) {
                    // The floppies of one game: the boot disk (or disk 1, or side A) starts, a save disk never; the others are one step away in Game options.
                    std::vector<std::pair<std::string, std::string>> files;
                    for (const Game::Variant &v : game->versions) files.push_back({v.path, v.label});
                    if (isFloppySet(files)) {
                        int best = 0;
                        for (size_t i = 1; i < files.size(); ++i)
                            if (floppyStartRank(files[i].second) < floppyStartRank(files[size_t(best)].second)) best = int(i);
                        recent = files[size_t(best)].first;
                    }
                }
                if (recent.empty()) { result.status = LaunchStatus::NeedsVersion; return result; }
                selected.path = recent;
            }
        }
    } else if (!versionId.empty()) {
        selected.path = versionId;
    }
    if (selected.path != ref.id) selected = [&] {
        Game g = ::GameLibrary::makeGame(*sys, selected.path);
        g.name = selected.name;
        return g;
    }();
    context_.preview.stop();
    context_.library.applyCoreAssociations();   // a core that was copied over since the GUI started counts now (an original and a DB9 build side by side)
    if (sys->name == "SNES" && patsgui::isMsuVersion(selected.path)) {   // Main finds cheats by the ROM's name: give the MSU-1 version the original's
        std::string inner;
        if (selected.isArchive()) inner = Archive::findRom(selected.path, sys->romExts);
        MsuCheats::link("/media/fat/cheats/SNES", selected.path, inner);
    }
    if (context_.launcher.launchGame(*sys, selected)) {
        if (context_.preferences.autoStartDisks()) {   // a C64 disk: LOAD"*",8,1 and RUN are typed once the core is up
            std::string file = selected.path;
            if (selected.isArchive()) file += "/" + Archive::findRom(selected.path, sys->romExts);
            context_.launcher.autoStartDisk(*sys, file);
        }
        // A disc is remembered under its game folder, the id the library knows; the disc file chosen in Game options is only how it was started.
        context_.history.remember(sys->name, sys->discBased ? ref.id : selected.path, selected.name);
        // Not an MSU-1 version: it starts first anyway, and a plain start from the API names it, which would replace the user's choice.
        if (severalVersions && !versionId.empty() && !patsgui::isMsuVersion(selected.path)) {
            VersionChoice choice;
            choice.load();
            choice.remember(sys->name, selected.name, selected.path);
        }
        context_.standDown = true;
        result.status = LaunchStatus::Started;
        ++revision_;
    } else {
        result.error = context_.launcher.lastError();
        context_.showError("Could not start " + selected.name, result.error);
    }
    return result;
}

// ---- disc

DiscStatus AppLibraryAdapter::disc() {
    discWanted_ = true;
    if (!discPolled_) pollDisc();   // the first look must not show the empty defaults
    return discStatusOf(discSnap_, coreSnap_, artSnap_);
}

DiscStatus AppLibraryAdapter::discPeek() {
    const DiscDriveService::Snapshot drive = context_.discDrive.snapshot();
    const DiscArtworkService::Snapshot art = context_.discArtwork.snapshot();
    DiscStatus s = discStatusOf(drive, context_.discCores.snapshot(), art);
    // A PlayStation disc without a known title is never looked up (DiscArtworkService::request): no artwork to wait for.
    const bool unnamed = drive.system == DiscDriveService::System::PlayStation && drive.title == "PlayStation disc";
    if (drive.state == DiscDriveService::MediaState::Readable && !drive.title.empty() && !unnamed) {
        s.artworkId = DiscArtworkService::cacheKeyOf(drive);
        s.artworkSearching = art.cacheKey == s.artworkId && art.state == DiscArtworkService::State::Searching;
    }
    return s;
}

DiscStatus AppLibraryAdapter::discStatusOf(const DiscDriveService::Snapshot &drive, const DiscCoreManager::Status &cores,
                                           const DiscArtworkService::Snapshot &art) const {
    DiscStatus s;
    switch (drive.state) {
        case DiscDriveService::MediaState::NoDrive:      s.media = DiscStatus::Media::NoDrive; break;
        case DiscDriveService::MediaState::NoDisc:       s.media = DiscStatus::Media::NoDisc; break;
        case DiscDriveService::MediaState::Checking:     s.media = DiscStatus::Media::Checking; break;
        case DiscDriveService::MediaState::Readable:     s.media = DiscStatus::Media::Readable; break;
        case DiscDriveService::MediaState::Unsupported:  s.media = DiscStatus::Media::Unsupported; break;
        case DiscDriveService::MediaState::Unreadable:   s.media = DiscStatus::Media::Unreadable; break;
    }
    switch (drive.system) {
        case DiscDriveService::System::PlayStation: s.console = DiscStatus::Console::PlayStation; break;
        case DiscDriveService::System::Saturn:      s.console = DiscStatus::Console::Saturn; break;
        default:                                    s.console = DiscStatus::Console::Unknown; break;
    }
    s.device = drive.device;
    s.model = drive.model;
    s.title = drive.title;
    s.identifier = drive.identifier;
    s.region = drive.region;
    s.error = drive.error;
    s.generation = drive.generation;
    s.coreReady = cores.readyFor(drive.system);
    s.packageBusy = context_.discInstaller.busy();
    if (!s.coreReady) {
        const bool rbfMissing = drive.system == DiscDriveService::System::PlayStation
            ? !cores.psxCoreInstalled
            : drive.system == DiscDriveService::System::Saturn && !cores.saturnCoreInstalled;
        s.blocker = rbfMissing ? DiscStatus::Blocker::CoreMissing : DiscStatus::Blocker::PackageMissing;
    }
    s.launching = launching_;
    s.backupBusy = backupJob_.active();
    if (s.coreReady) {   // Classic: ready, but the MGL path is empty -> A says "The Physical Disc MGL is unavailable."
        const std::string &mgl = drive.system == DiscDriveService::System::PlayStation ? cores.psxMgl : cores.saturnMgl;
        s.mglMissing = mgl.empty();
    }
    switch (art.state) {
        case DiscArtworkService::State::Idle:      s.artState = DiscStatus::ArtState::Idle; break;
        case DiscArtworkService::State::Searching:
            // Backstop: an artwork lookup that has run for two minutes is shown as "none found".
            s.artState = std::chrono::steady_clock::now() - artSearchStarted_ > std::chrono::seconds(120)
                ? DiscStatus::ArtState::Missing : DiscStatus::ArtState::Searching;
            break;
        case DiscArtworkService::State::Ready:     s.artState = DiscStatus::ArtState::Ready; break;
        case DiscArtworkService::State::Missing:   s.artState = DiscStatus::ArtState::Missing; break;
    }
    s.year = art.releaseYear;
    s.players = art.players;
    s.rating = art.rating;
    s.coop = art.coop;
    s.overview = art.overview;
    s.screenshotCount = int(art.screenshots.size());
    return s;
}

Art AppLibraryAdapter::discArt(ArtSize size) {
    discWanted_ = true;
    if (artSnap_.boxart.empty()) return Art();
    const ArtBounds b = artBounds(size);
    return artFor("disc|" + artSnap_.boxart + "|" + std::to_string(b.width), {artSnap_.boxart}, b.width, b.height, true);
}

Art AppLibraryAdapter::discScreenshot(int index, ArtSize size) {
    discWanted_ = true;
    if (index < 0 || index >= int(artSnap_.screenshots.size())) return Art();
    const std::string &path = artSnap_.screenshots[size_t(index)];
    const ArtBounds b = artBounds(size);
    return artFor("shot|" + path + "|" + std::to_string(b.width), {path}, b.width, b.height, false);
}

void AppLibraryAdapter::startDisc() {
    if (backupJob_.active()) return;   // the drive is busy with the backup
    const DiscDriveService::Snapshot drive = context_.discDrive.snapshot();
    if (launching_ || drive.state != DiscDriveService::MediaState::Readable) return;
    const DiscCoreManager::Status cores = context_.discCores.snapshot();
    if (cores.readyFor(drive.system)) {   // Classic: no recheck without an MGL
        const std::string &mgl = drive.system == DiscDriveService::System::PlayStation ? cores.psxMgl : cores.saturnMgl;
        if (mgl.empty()) { context_.notify("The Physical Disc MGL is unavailable.", 5.0f); return; }
    }
    // Same sequence as the Classic Disc screen: a fresh look at the disc and the core first.
    launching_ = true;
    launchGeneration_ = drive.generation;
    launchRevision_ = context_.discCores.requestInspection();
    launchStarted_ = std::chrono::steady_clock::now();
    context_.discDrive.requestProbe();
    DebugLog::info("app disc launch: fresh disc/core recheck started");
    context_.notify("Rechecking disc and Physical Disc core…", 4.0f);
    ++revision_;
}

void AppLibraryAdapter::stepDiscLaunch() {
    if (!launching_) return;
    const DiscDriveService::Snapshot drive = context_.discDrive.snapshot();
    const DiscCoreManager::Status cores = context_.discCores.snapshot();
    auto stop = [&](const char *why, const char *message) {
        launching_ = false;
        DebugLog::warn(std::string("app disc launch: ") + why);
        context_.notify(message, 5.0f);
        ++revision_;
    };
    if (std::chrono::steady_clock::now() - launchStarted_ > std::chrono::seconds(15))
        return stop("recheck timed out", "Disc/core recheck timed out. Press Play to try again.");
    if (context_.discInstaller.busy())
        return stop("package update started", "Physical Disc package update started. Press Play when it finishes.");
    if (drive.state == DiscDriveService::MediaState::Checking || cores.inspectionRevision < launchRevision_) return;
    if (drive.generation != launchGeneration_)
        return stop("disc changed", "Disc changed during the check. Press Play again.");
    std::string mgl;
    if (drive.system == DiscDriveService::System::PlayStation) mgl = cores.psxMgl;
    if (drive.system == DiscDriveService::System::Saturn) mgl = cores.saturnMgl;
    launching_ = false;
    ++revision_;
    if (drive.state == DiscDriveService::MediaState::Readable && cores.readyFor(drive.system) && !mgl.empty()) {
        if (context_.launcher.launchPhysicalDisc(mgl)) context_.standDown = true;
        else context_.showError("Could not start Physical Disc", context_.launcher.lastError());
    } else {
        context_.notify("Disc or Physical Disc core is no longer ready. Check the status and retry.", 6.0f);
    }
}

void AppLibraryAdapter::cancelDiscLaunch() {
    if (!launching_) return;
    launching_ = false;
    ++revision_;
}

void AppLibraryAdapter::rescanDisc() {
    if (backupJob_.active()) return;
    context_.discDrive.requestProbe();
    ++revision_;
}

void AppLibraryAdapter::reloadDiscArt() {
    const DiscDriveService::Snapshot drive = context_.discDrive.snapshot();
    if (drive.state != DiscDriveService::MediaState::Readable || drive.system == DiscDriveService::System::Unknown) return;
    if (!artSnap_.boxart.empty()) {
        const size_t slash = artSnap_.boxart.find_last_of('/');
        const std::string dir = slash == std::string::npos ? std::string() : artSnap_.boxart.substr(0, slash + 1);
        std::vector<std::string> paths{artSnap_.boxart};
        for (int i = 1; i <= 4; ++i) paths.push_back(dir + "screenshot-" + std::to_string(i) + ".jpg");
        context_.images.invalidateCandidates(paths);
    }
    converted_.clear();
    context_.discArtwork.reload(drive);
    ++revision_;
}

// ---- Backup disc

namespace {

const char *backupSystemFolder(DiscDriveService::System system) {
    return system == DiscDriveService::System::Saturn ? "Saturn" : system == DiscDriveService::System::PlayStation ? "PSX" : "";
}

}  // namespace

DiscBackupPlan AppLibraryAdapter::backupPlan() {
    DiscBackupPlan plan;
    if (!discPolled_) pollDisc();
    const DiscDriveService::Snapshot &d = discSnap_;
    if (backupJob_.active() || d.state != DiscDriveService::MediaState::Readable || !*backupSystemFolder(d.system)) return plan;
    std::string title = d.title;
    std::string region = d.region;
    if (d.system == DiscDriveService::System::Saturn && !d.indexTitle.empty()) title = d.indexTitle;
    if (d.system == DiscDriveService::System::PlayStation && (title.empty() || title == "PlayStation disc")) title = d.identifier;
    plan.name = discbackup::backupName(title, region, d.discNumber, d.discCount);
    const std::vector<discbackup::Volume> volumes = discbackup::usbVolumes();
    plan.existing = discbackup::findExisting(volumes, backupSystemFolder(d.system), plan.name);
    for (const discbackup::Volume &v : volumes) {
        BackupTarget t;
        t.id = v.path;
        t.name = v.name;
        t.freeBytes = v.freeBytes;
        t.totalBytes = v.totalBytes;
        plan.targets.push_back(t);
    }
    plan.available = true;
    return plan;
}

bool AppLibraryAdapter::startBackup(const std::string &targetId) {
    const DiscBackupPlan plan = backupPlan();
    if (!plan.available || !plan.existing.empty()) return false;
    discbackup::Request request;
    bool found = false;
    for (const discbackup::Volume &v : discbackup::usbVolumes())
        if (v.path == targetId) { request.volume = v; found = true; }
    if (!found) return false;
    request.system = backupSystemFolder(discSnap_.system);
    request.name = plan.name;
    backupJob_.reset();
    backupListed_ = false;
    if (!backupJob_.start(discSnap_.device, request)) return false;
    context_.discDrive.setPaused(true);   // the polling leaves the drive alone while it is read
    backupHoldsDrive_ = true;
    backupDrawn_ = std::chrono::steady_clock::time_point();
    ++revision_;
    return true;
}

void AppLibraryAdapter::stepBackup() {
    if (backupFinishing_ > 0) {
        ++revision_;
        if (--backupFinishing_ == 0) {
            const DiscBackupJob::Status done = backupJob_.status();
            if (context_.settingsHost.reloadLibrary) context_.settingsHost.reloadLibrary();
            // Box art for the new game, the way "Prepare box art" gets it (one game, the same lookup).
            MediaScraper *scraper = context_.settingsHost.scraper;
            if (scraper && !scraper->running()) {
                scraper->startGame(context_.library.database(), MediaScraper::Options(), done.system, done.outcome.path);
                backupArtPending_ = true;
            }
            backupJob_.reset();
        }
        return;
    }
    if (backupArtPending_) {   // the box art arrived on disk: the library takes it up
        MediaScraper *scraper = context_.settingsHost.scraper;
        if (!scraper || !scraper->running()) {
            backupArtPending_ = false;
            if (scraper && (scraper->fetched() || scraper->prepared()) && context_.settingsHost.reloadLibrary) context_.settingsHost.reloadLibrary();
        }
    }
    const DiscBackupJob::Status st = backupJob_.status();
    const auto now = std::chrono::steady_clock::now();
    if (st.running) {
        if (now - backupDrawn_ >= std::chrono::milliseconds(500)) {   // the bar moves a couple of times a second, not at every read
            backupDrawn_ = now;
            ++revision_;
        }
        return;
    }
    if (backupHoldsDrive_) {   // it just ended
        backupHoldsDrive_ = false;
        context_.discDrive.setPaused(false);   // one fresh look at the disc
        ++revision_;
        if (st.finished) {
            using discbackup::Result;
            switch (st.outcome.result) {
                case Result::Done: {
                    // The backup goes into the saved list of its system at once, so it can be started without a scan.
                    const std::unique_ptr<GameDatabase> list = GameDatabase::open();
                    GameDatabase &db = *list;
                    bool listed = false;
                    if (db.exists() && db.load() && db.amendSystem(st.system, st.outcome.path, &listed) && listed) {
                        backupListed_ = true;
                        backupReloadPending_ = true;   // the reload (a few seconds, the screen stands still) waits until the dialog is closed
                    } else {
                        DebugLog::warn("disc backup: not added to the game list: " + db.lastError());
                    }
                    context_.notify("Backup finished: " + st.name, 6.0f);
                    break;
                }
                case Result::Cancelled: break;
                default: context_.notify("The disc backup did not finish.", 6.0f); break;
            }
        }
    }
}

DiscBackupState AppLibraryAdapter::backupState() {
    DiscBackupState s;
    const DiscBackupJob::Status st = backupJob_.status();
    if (!st.running && !st.finished) return s;
    if (backupFinishing_ > 0) { s.phase = DiscBackupState::Phase::Finishing; s.name = st.name; return s; }
    s.name = st.name;
    s.target = st.volumeName;
    s.totalBytes = uint64_t(st.progress.total ? st.progress.total : st.outcome.sectors) * discbackup::kSectorSize;
    s.doneBytes = uint64_t(st.progress.done) * discbackup::kSectorSize;
    if (st.running) {
        s.phase = DiscBackupState::Phase::Running;
        if (st.elapsedSeconds >= 5.0 && st.progress.done > 0) {   // a figure only once it means something
            s.bytesPerSecond = double(s.doneBytes) / st.elapsedSeconds;
            const double left = double(s.totalBytes - s.doneBytes) / s.bytesPerSecond;
            s.secondsLeft = int(left + 0.5);
        }
        return s;
    }
    using discbackup::Result;
    const discbackup::Outcome &o = st.outcome;
    s.path = o.path;
    s.detail = o.detail;
    s.verified = o.dataChecked;
    s.badSector = o.badLba;
    s.neededBytes = o.bytesNeeded;
    s.freeBytes = o.bytesFree;
    s.doneBytes = s.totalBytes = uint64_t(o.sectors) * discbackup::kSectorSize;
    switch (o.result) {
        case Result::Done: s.phase = DiscBackupState::Phase::Done; s.listed = backupListed_; break;
        case Result::Cancelled: s.phase = DiscBackupState::Phase::Cancelled; break;
        default:
            s.phase = DiscBackupState::Phase::Failed;
            s.failure = o.result == Result::Exists ? DiscBackupState::Failure::Exists
                      : o.result == Result::NoSpace ? DiscBackupState::Failure::NoSpace
                      : o.result == Result::ReadError ? DiscBackupState::Failure::Unreadable
                      : o.result == Result::WriteError ? DiscBackupState::Failure::Write : DiscBackupState::Failure::Drive;
            break;
    }
    return s;
}

void AppLibraryAdapter::cancelBackup() {
    backupJob_.cancel();
    ++revision_;
}

void AppLibraryAdapter::clearBackup() {
    const DiscBackupJob::Status st = backupJob_.status();
    if (backupReloadPending_ && st.finished) {
        // The reload stands the screen still for a few seconds: say so first. The message is drawn for a couple of frames, then stepBackup() reloads.
        backupReloadPending_ = false;
        backupFinishing_ = 2;
        ++revision_;
        return;
    }
    backupJob_.reset();
    ++revision_;
}
