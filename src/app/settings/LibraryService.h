#pragma once

// What the Library category needs from the host (Classic: Preferences, LibraryScan, MediaScraper, TheGamesDBClient,
// ScreenScraperService / ScreenScraperSettings, CoreMraUpdater, App::reloadLibrary). Owned and extended by the
// Library category agent: add what the rows and pages need, nothing else. Every method mirrors one Classic call;
// the comment names it. All calls are cheap and never block: a long task is a state machine that the host
// advances in update(). available() == false means the host has no implementation yet: the category then
// behaves as the plain first level does today (values in memory, nothing happens on A).

#include <cstdint>
#include <string>
#include <vector>

namespace patsgui {

// Game data -> TheGamesDB (Classic: TheGamesDBClient::CheckState / checkStatus() / configured()).
struct TheGamesDbStatus {
    enum class State { NotChecked, Checking, Success, InvalidOrLimited, NetworkError, InvalidResponse };
    State state = State::NotChecked;
    bool configured = false;      // an API key is in the settings file
    std::string text;             // the row's value: checkStatus()
    std::string settingsPath;     // TheGamesDBClient::settingsPath(), named in the "add your key" notice
};

// Game data -> RomM: the user's own RomM server (RommClient). The secrets are never handed out, only whether they are set.
struct RommStatus {
    enum class State { NotChecked, Checking, Ok, Rejected, Unreachable, NotRomm };
    State state = State::NotChecked;
    bool configured = false;      // a server address and a token or a user name and password
    std::string text;             // the Status row's value: "Not configured", "Checking…", "RomM 5.5.2 · alice", "Login not accepted"
    std::string server;           // the address as stored, empty = none
    std::string user;
    bool tokenSet = false, passwordSet = false;
};

// Game data -> ScreenScraper.fr -> Account (Classic: ScreenScraperService::Account).
struct ScreenScraperAccount {
    enum class State { Unknown, Checking, Ok, NoDeveloperLogin, NoUserLogin, Rejected, DeveloperRejected, Unavailable,
                       Blocked, Other };
    State state = State::Unknown;
    std::string detail;           // ScreenScraperService::Account::detail, unchanged (plain words for the settings page)
};

// The game-list scan (Classic: LibraryScan, driven by ScanScreen). A state machine the host steps.
struct ScanProgress {
    enum class State { Idle, Discovering, Scanning, Writing, Done, Failed };
    struct Item { std::string name, status; bool active = false, done = false; };
    State state = State::Idle;
    std::string statusLine;       // LibraryScan::statusLine()
    uint64_t systemsFound = 0, gamesFound = 0;
    std::vector<std::string> rebuilt;   // a scan of some systems only: their names (LibraryScan::rebuiltSystems()); empty: everything
    float progress = 0.0f;        // LibraryScan::progress(), 0..1
    std::vector<Item> items;      // LibraryScan::progressItems() (only the first-run wizard shows them; Settings does not)
    std::string error;            // also the text of a cancelled scan: "Scan cancelled. The game list was not replaced."
};

// What the "Drives" step shows of a scan root: its size and free space (statvfs). Zero total: unknown.
struct DriveSpace {
    uint64_t totalBytes = 0, freeBytes = 0;
};

// Library -> Game folders: where the games are. A drive or a folder the user added.
struct GameFolderEntry {
    std::string path;
    bool added = false;       // added by the user (it can be removed)
    bool on = true;           // its games are read
    bool reachable = true;    // false: not connected, not mounted
    int systems = 0;          // system folders found in it
};
struct GameFolderSettings {
    bool merge = false;       // a system found in several folders: read all of them
    std::vector<GameFolderEntry> entries;
};
enum class GameFolderAdd { Ok, NotAbsolute, NotFound, AlreadyThere, Covered };

// The box-art job (Classic: MediaScraper, driven by ScanScreen's artwork pages).
struct ArtworkProgress {
    enum class State { Idle, Preparing, Working, Done, Failed };
    State state = State::Idle;
    std::string statusLine;       // MediaScraper::statusLine()
    uint64_t fetched = 0, prepared = 0, skipped = 0, missing = 0;
    uint64_t fromOthers = 0;      // covers (part of `fetched`) that came from RomM, TheGamesDB or ScreenScraper, not libretro
    uint64_t fromRomm = 0;        // of `fromOthers`, the covers from the user's RomM server
    uint64_t covers = 0, backgrounds = 0;   // `fetched` told apart: box art covers (the other sources' included) and backgrounds
    float progress = 0.0f;        // MediaScraper::progress(), 0..1
    int64_t etaSeconds = -1;      // MediaScraper::estimatedRemainingSeconds(); -1 before the first game is done
    uint64_t totalGames = 0;      // Library::database().totalGames()
    std::string error;
    std::string missesFile;       // MediaScraper::kMissesFile, named on the Done page when games had no cover
};

// The sources of game info (Settings -> Game data -> Game info), a mask for startGameInfo().
enum GameInfoSource : unsigned { kGameInfoLibretro = 1, kGameInfoLaunchBox = 2, kGameInfoRomm = 4 };

// What one source did in the last run.
struct GameInfoSourceResult {
    bool selected = false;
    bool ok = false;              // it produced files
    uint64_t systems = 0;         // systems that have its file now
    uint64_t games = 0;           // LaunchBox, RomM: games read for those systems
    uint64_t rated = 0;           // LaunchBox, RomM: of them with a rating
    std::string error;            // plain words, empty when it went well or was not chosen
};

// The game-info job (Settings -> Game data -> Game info): facts about the games from the sources the user chose, and the community
// rating from LaunchBox.
struct GameInfoProgress {
    enum class State { Idle, Working, Done, Failed };
    State state = State::Idle;
    std::string statusLine;
    float progress = 0.0f;        // 0..1, over all chosen sources
    uint64_t updated = 0;         // libretro: systems that got their facts
    uint64_t withoutData = 0;     // libretro: systems with no facts online (disc systems) or that failed
    GameInfoSourceResult libretro, launchBox, romm;
    std::string error;            // also the text of a stopped job
};

// A game no cover could be found for (Settings -> Library -> Missing box art): what the box art run keeps in BoxartMisses.
struct MissingCover {
    std::string path;       // the game (the key to retry it by)
    std::string system;     // the system's name, for the list
    std::string title;
    std::string sources;    // the sources that were asked, in plain words ("libretro, TheGamesDB")
};

// A system the cover search can be limited to (Classic: ScanScreen::refreshArtworkSystems()).
struct ArtworkSystem {
    std::string key, name;
    uint64_t games = 0;
};

// The Core and MRA updater (Classic: CoreMraUpdater). Snapshot mirrors CoreMraSnapshot.
struct CoreMraFile {
    enum class Type { ArcadeCore, ConsoleCore, OtherCore, ArcadeMra };
    enum class Status { UpToDate, Missing, UpdateAvailable, Modified, Error };
    std::string path, name;
    uint64_t size = 0;
    Type type = Type::ArcadeCore;
    Status status = Status::Missing;
    bool selected = false;
};
struct CoreMraProgress {
    enum class Phase { Idle, Checking, Ready, Installing, Complete, Failed };
    Phase phase = Phase::Idle;
    std::vector<CoreMraFile> entries;
    uint64_t completed = 0, totalFiles = 0, current = 0, currentBytes = 0, currentTotal = 0, installed = 0, failed = 0;
    std::string message, detail;
    std::vector<std::pair<std::string, CoreMraFile::Status>> recent;   // last files checked, oldest first
    int64_t checkedAt = 0;        // epoch seconds
    bool fromCache = false;
};

class LibraryService {
public:
    virtual ~LibraryService() = default;
    virtual bool available() const = 0;
    // The host calls this once per frame while the Settings tab is shown: step the scan / artwork job /
    // updater, refresh the account state. Cheap when idle.
    virtual void update(float deltaSeconds) = 0;

    // ---- Preferences (Classic: Preferences, SettingsScreen::buildRows)
    virtual bool organizeGameVersions() const = 0;                         // organizeGameVersions()
    virtual void setOrganizeGameVersions(bool on) = 0;                     // + Context::onGameVersionSettingChanged
    virtual bool screenScraperEnabled() const = 0;
    virtual void setScreenScraperEnabled(bool on) = 0;                     // on: forgetAccount + checkAccount; off: preview.stop()
    virtual int screenScraperVolume() const = 0;                           // percent, 0 = Off
    virtual void setScreenScraperVolume(int percent) = 0;
    virtual std::string screenScraperRegion() const = 0;                   // "eu" "us" "jp"
    virtual void setScreenScraperRegion(const std::string &region) = 0;
    // The order of the regions ("us,eu,jp" and the other five), the language of descriptions ("en" "de" "fr" "es" "it" "pt") and whether
    // pictures follow the game file instead of the order.
    virtual std::string regionOrder() const { return "us,eu,jp"; }
    virtual void setRegionOrder(const std::string &order) { (void)order; }
    virtual std::string language() const { return "en"; }
    virtual void setLanguage(const std::string &language) { (void)language; }
    virtual bool artRegionFromFile() const { return false; }
    virtual void setArtRegionFromFile(bool on) { (void)on; }
    virtual int screenScraperDelay() const = 0;                            // seconds
    virtual void setScreenScraperDelay(int seconds) = 0;
    virtual int screenScraperStorageLimitMb() const = 0;                   // 0 = Unlimited
    // The videos downloaded so far (Classic: ScreenScraperCache::videos()): one entry per file, sorted by title.
    // `id` names the file for deleteScrapedVideo(). `system` is the system's name, empty when not known.
    struct ScrapedVideo {
        std::string id, title, system;
        long long bytes = 0;
    };
    virtual std::vector<ScrapedVideo> scrapedVideos() = 0;
    virtual bool deleteScrapedVideo(const std::string &id) = 0;
    virtual size_t deleteAllScrapedVideos() = 0;
    virtual void setScreenScraperStorageLimitMb(int megabytes) = 0;

    // ---- Reload saved game list (Classic: setScanningAllowed(true); App::reloadLibrary(); setScanningAllowed(false))
    virtual void reloadSavedGameList() = 0;

    // ---- Arcade (Settings -> Cores)
    virtual bool skipArcadeVerification() const { return false; }          // Preferences::skipArcadeVerification(); off by default
    virtual void setSkipArcadeVerification(bool on) { (void)on; }
    virtual bool clearMraCache() { return false; }                         // LibraryScan::clearArcadeCache()
    // What "Core and MRA updates" covers besides the official cores and MRAs (Preferences::setCoreSources); all off by default.
    enum class CoreSource { Alternatives, JtCores, JtMras };
    virtual bool coreSource(CoreSource source) const { (void)source; return false; }
    virtual void setCoreSource(CoreSource source, bool on) { (void)source; (void)on; }

    // ---- TheGamesDB
    virtual bool theGamesDbBoxart() const = 0;                             // Preferences::theGamesDbBoxart(); off by default
    virtual void setTheGamesDbBoxart(bool on) = 0;
    virtual TheGamesDbStatus theGamesDb() const = 0;
    virtual bool startTheGamesDbCheck() = 0;                               // startApiKeyCheck()
    // Writes the API key into thegamesdb-settings.ini (TheGamesDBClient::saveKey); empty removes it. False: nothing changed.
    virtual bool saveTheGamesDbKey(const std::string &key) = 0;

    // ---- RomM (Settings -> Game data -> RomM). Defaults: a host without it (the rows then say "Not configured" and nothing is saved).
    virtual RommStatus romm() const { RommStatus s; s.text = "Not configured"; return s; }
    // The connection test (RommClient::startCheck); false when nothing can be checked or a check runs already.
    virtual bool startRommCheck() { return false; }
    // Saves one value of the login: "url", "token", "user" or "password" (empty removes it). False: nothing changed, `error` says why
    // in plain words (an address that cannot be used, a file that could not be written).
    virtual bool saveRommSetting(const std::string &field, const std::string &value, std::string &error) {
        (void)field; (void)value;
        error = "RomM is not available here.";
        return false;
    }

    // ---- ScreenScraper account
    virtual ScreenScraperAccount account() const = 0;
    virtual void checkAccount() = 0;                                       // forgetAccount() + checkAccount()
    virtual std::string screenScraperUser() const = 0;                     // ScreenScraperSettings::load().userId
    virtual bool screenScraperPasswordSet() const = 0;
    // ScreenScraperSettings::save("SCREENSCRAPER_SSID" | "SCREENSCRAPER_SSPASSWORD", value); on success the host
    // also forgets the account and re-checks it when video previews are on. False: the file could not be written.
    virtual bool saveScreenScraperLogin(bool user, const std::string &value) = 0;

    // ---- Build game list / Prepare box art (Classic: ScanScreen pages Intro, Working, ArtworkOffer, ...)
    virtual std::vector<std::string> scanRoots() const = 0;                // LibraryScan::detectRoots()
    virtual DriveSpace driveSpace(const std::string &root) const = 0;      // statvfs(root); {0, 0} when it cannot be read
    // How many folder levels below a system's folder the next scan reads (the "Search depth" step); the next startScan / startScanSystems uses it
    // once, any later one (the API, the first-run guide) reads one level again. Default: ignored.
    virtual void setScanDepth(int levels) { (void)levels; }
    virtual void startScan(const std::vector<std::string> &roots) = 0;
    // The same scan limited to some systems (their database keys, "Arcade" is one): only their folders are read and only their lists rebuilt, the
    // rest of the saved game list is kept (LibraryScan::start). Default: a scan of everything.
    virtual void startScanSystems(const std::vector<std::string> &roots, const std::vector<std::string> &systemKeys) { (void)systemKeys; startScan(roots); }
    // The systems of the saved game list, by name, with their number of games: what "Which systems?" offers. Empty: there is no saved list yet.
    virtual std::vector<ArtworkSystem> scanSystems() const { return {}; }
    virtual void cancelScan() = 0;
    virtual ScanProgress scan() const = 0;
    // The systems with games and a cover set online, sorted by name (case-insensitive); and the game count of the
    // whole library ("All systems"). Classic reads them once when the artwork page opens.
    virtual std::vector<ArtworkSystem> artworkSystems() const = 0;
    virtual uint64_t libraryGameCount() const = 0;
    // Classic App::closeScan(): the scan / box-art pages ended; reloads the library when the box-art job of this
    // visit fetched or prepared anything (new covers must reach the image cache).
    virtual void libraryTaskClosed() = 0;
    // The system keys to prepare; empty = all systems (MediaScraper::start takes the list).
    virtual void startArtwork(const std::vector<std::string> &systemKeys) = 0;
    virtual void cancelArtwork() = 0;
    virtual ArtworkProgress artwork() const = 0;
    // The games no cover was found for in the last runs (libretro, then TheGamesDB and ScreenScraper when they are set up), and the way to ask again:
    // for the given games, or for all of them when the list is empty. The run is the box art job (artwork() reports it); the other sources are asked
    // again even for games they had nothing for less than 30 days ago.
    virtual std::vector<MissingCover> missingCovers() const { return {}; }
    virtual void retryCovers(const std::vector<std::string> &paths) { (void)paths; }

    // ---- Game info: developer, publisher, genre, year and players from the libretro database and from LaunchBox, which also gives
    // the community rating, and from the user's RomM server (also descriptions and covers), for every system that has them. `sources` is a mask of GameInfoSource.
    // Starts the run (a step per frame in the host's loop); the Library's detail views read the files.
    virtual void startGameInfo(unsigned sources) = 0;
    virtual void cancelGameInfo() = 0;
    virtual GameInfoProgress gameInfo() const = 0;
    // True when a source's files are on the card already (the wizard's question then says "Update").
    virtual bool gameInfoSourcePresent(unsigned source) const = 0;
    // The other names LaunchBox knows the games by are on the card (Game info with LaunchBox ran after they were added); the box art search uses them.
    // True by default: a service without them has no hint to give.
    virtual bool launchBoxNamesPresent() const { return true; }

    // Game folders. The page edits a copy; nothing changes before saveGameFolders().
    virtual GameFolderSettings gameFolders() = 0;
    // Checks a typed folder against the edited list and returns its entry. Nothing is stored.
    virtual GameFolderAdd checkGameFolder(const GameFolderSettings &edited, const std::string &typed, GameFolderEntry &entry) = 0;
    virtual void saveGameFolders(const GameFolderSettings &settings) = 0;
    bool gameInfoPresent() const {
        return gameInfoSourcePresent(kGameInfoLibretro) || gameInfoSourcePresent(kGameInfoLaunchBox) || gameInfoSourcePresent(kGameInfoRomm);
    }

    // ---- First-run Jump Start (Classic: ScanScreen::handle() page JumpStart, update() after the scan; src/app/FirstRun.cpp)
    // The quick scan of up to 20 games per system (and 20 working Arcade games) on every detected drive:
    // LibraryScan::startJumpStart(detectRoots(), 20, 20). Progress and end are scan(), like startScan().
    virtual void startJumpStart() = 0;
    // The cover step after it: MediaScraper::start with boxart only (no backgrounds), all systems. Progress is artwork().
    virtual void startJumpStartArtwork() = 0;

    // ---- Core and MRA updates (Classic: CoreMraUpdater, internetRouteAvailable())
    virtual bool internetRouteAvailable() const = 0;
    virtual bool startCoreCheck(bool fresh) = 0;
    virtual void cancelCoreCheck() = 0;
    virtual bool startCoreInstall() = 0;
    virtual void selectAllMissingOrOutdated() = 0;
    virtual bool toggleCoreSelected(size_t index) = 0;
    // The latest snapshot. The host refreshes it in update() (about 10 Hz while checking or installing, at once after
    // every call above): the real snapshot copies up to 3000 entries, so it is never taken per call.
    virtual const CoreMraProgress &cores() const = 0;
};

}  // namespace patsgui
