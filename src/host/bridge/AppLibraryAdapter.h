#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "ArcadeScan.h"
#include "DiscBackupJob.h"
#include "GameScreenshotService.h"
#include "LaunchBoxMetadata.h"
#include "LibretroMetadata.h"
#include "Screen.h"
#include "SubFolders.h"
#include "app/Library.h"

// Implements the new GUI's library interface (src/app/Library.h) on top of the Classic GUI's Library,
// Favorites, History, HiddenSystems, ImageCache and the disc services. It holds no Classic behavior of
// its own: every call is a thin translation, and slow work (counting, searching) is done in small
// steps from update(). Classic objects are reached through Context; ids are names and ROM paths, so a
// library reload never leaves a dangling pointer.
class AppLibraryAdapter : public patsgui::Library {
public:
    explicit AppLibraryAdapter(Context &context);

    // True when the Classic library has systems, i.e. there is something to show.
    static bool ready(const Context &context);

    void update(float deltaSeconds) override;
    uint64_t revision() const override { return revision_; }
    void refresh() override;

    std::vector<patsgui::SystemInfo> systems() override;
    std::vector<patsgui::SystemCore> systemCores() override;   // Settings -> Cores -> System to core association
    std::vector<patsgui::CoreChoice> coreChoices(const patsgui::SystemId &system) override;
    bool chooseCore(const patsgui::SystemId &system, const std::string &choiceId) override;
    bool showArcadeInSystems() override;
    bool arcadeVerdicts(std::vector<std::string> &working, std::vector<std::string> &broken) override;
    std::vector<patsgui::SystemId> systemsMissingBios() override;   // Systems tab: tiles of systems whose BIOS check found a gap   // Systems tab: the Classic "Show Arcade in Consoles" preference
    void setSystemHidden(const patsgui::SystemId &system, bool hidden) override;
    patsgui::Art systemArt(const patsgui::SystemId &system, patsgui::ArtSize size) override;
    bool ready() override { return iconsWarm_; }

    int gameCount(const patsgui::SystemId &system, patsgui::Works filter = patsgui::Works::All) override;
    std::vector<patsgui::GameInfo> games(const patsgui::SystemId &system, int offset, int count,
                                         patsgui::Works filter = patsgui::Works::All) override;
    int jumpLetter(const patsgui::SystemId &system, int fromIndex, int direction,
                   patsgui::Works filter = patsgui::Works::All) override;
    patsgui::Art gameArt(const patsgui::GameRef &game, patsgui::ArtSize size, bool priority = false) override;
    patsgui::Art gameOptionsArt(const patsgui::GameRef &game, patsgui::ArtSize size, bool priority = false) override;
    patsgui::Art gameArtFit(const patsgui::GameRef &game, int width, int height, bool priority = false, bool large = false) override;
    patsgui::Art gameBackground(const patsgui::GameRef &game, int width, int height) override;

    std::vector<patsgui::GameInfo> favorites() override;        // the Favorites tab's list (Classic GamesScreen favorites mode)
    std::vector<patsgui::GameInfo> homeFavorites() override;    // Home's strip (Classic HomeScreen::refresh)
    std::vector<patsgui::GameInfo> recents() override;
    bool toggleFavorite(const patsgui::GameRef &game) override;
    void removeRecent(const patsgui::GameRef &game) override;
    // Game playlists (Playlists in the Context; the built-in lists are favorites and the history).
    std::vector<patsgui::PlaylistInfo> playlists() override;
    bool hasUserPlaylists() override { return !context_.playlists.lists().empty(); }
    std::vector<patsgui::GameInfo> playlistGames(const std::string &list) override;
    std::vector<std::string> playlistsWithGame(const patsgui::GameRef &game) override;
    patsgui::PlaylistResult addToPlaylist(const patsgui::GameRef &game, const std::string &list) override;
    patsgui::PlaylistResult removeFromPlaylist(const patsgui::GameRef &game, const std::string &list) override;
    patsgui::PlaylistResult checkPlaylistName(const std::string &name, std::string &clean, const std::string &ignoreList = std::string()) override;
    patsgui::PlaylistResult createPlaylist(const std::string &name, const std::string &icon, std::string &idOut) override;
    patsgui::PlaylistResult renamePlaylist(const std::string &list, const std::string &name) override;
    patsgui::PlaylistResult setPlaylistIcon(const std::string &list, const std::string &icon) override;
    patsgui::PlaylistResult deletePlaylist(const std::string &list) override;
    int favoritesView() override;                       // Favorites tab
    void setFavoritesView(int view) override;

    int homeView() override;                            // Home tab: the search results' view
    void setHomeView(int view) override;
    bool viewsIndividual() override;

    // Games tab: remembered view, screenshots of the Game options, the video preview.
    int gamesView(bool oneSystem) override;
    int arcadeView() override;                          // Arcade tab: the global Game view, Grid in Individual mode
    void setGamesView(bool oneSystem, int view) override;
    patsgui::ScreenshotState gameScreenshots(const patsgui::GameRef &game) override;
    bool showGameScreenshots() const override { return context_.preferences.showScreenshots(); }
    // A different box art (BoxartChooser): the sources are asked while the picker is open, the chosen cover replaces the game's files.
    bool canChooseBoxart(const patsgui::GameRef &game) override;
    void startBoxartSearch(const patsgui::GameRef &game) override;
    // The API's upload: a picture file becomes the game's cover (decoded, shrunk, written), the screen shows it at once. False when it cannot be read.
    bool setBoxartFromFile(const patsgui::GameRef &game, const std::string &file, const std::string &source = "user",
                           const std::string &region = std::string(), bool chosen = true);
    patsgui::BoxartSearch boxartSearch() override;
    void endBoxartSearch() override;
    patsgui::Art boxartCandidateArt(const std::string &id) override;
    void chooseBoxart(const patsgui::GameRef &game, const std::string &id) override;
    patsgui::BoxartSave boxartSave() override;
    patsgui::RaGameProgress gameAchievements(const patsgui::GameRef &game, const std::string &versionId) override;
    void refreshGameAchievements(const patsgui::GameRef &game, const std::string &versionId);   // the API's POST: ask RetroAchievements again
    ui::ImagePtr achievementImage(const std::string &path) override { return achievements_ ? achievements_->image(path) : ui::ImagePtr(); }
    // The RetroAchievements service the achievements come from (set by PatsGuiScreen once both exist; null = none).
    void setAchievements(patsgui::RetroAchievementsService *service) { achievements_ = service; }
    patsgui::Art gameScreenshot(const patsgui::GameRef &game, int index, patsgui::ArtSize size,
                                bool priority = false) override;
    void focusPreview(const patsgui::GameRef &game, int slotWidth, int slotHeight) override;
    patsgui::PreviewState preview() override;
    ui::ImagePtr previewFrame() override { return previewImage_; }
    uint64_t previewFrameSerial() const override { return previewSerial_; }

    void setSearch(const std::string &query, const patsgui::SystemId &scope) override { setSearch(query, scope, 0); }
    patsgui::SearchState searchState() override { return searchState(0); }
    void setSearch(const std::string &query, const patsgui::SystemId &scope, int owner) override;
    patsgui::SearchState searchState(int owner) override;
    bool matchesSearch(const std::string &title, const std::string &systemName, const std::string &query) override;

    bool gameInfoAvailable() override;
    std::vector<patsgui::FilterChoice> filterChoices(patsgui::FilterField field, const patsgui::SystemId &scope) override;
    patsgui::GameFilter gameFilter() override { return filter_; }
    void setGameFilter(const patsgui::GameFilter &filter) override;
    std::vector<patsgui::GameFolder> gameFolders(const patsgui::SystemId &system) override;
    void setGameFolder(const patsgui::SystemId &system, const std::string &key) override;
    std::string rememberedFolder(const patsgui::SystemId &system) override;
    void rememberFolder(const patsgui::SystemId &system, const std::string &key) override;
    void setFolderHidden(const patsgui::SystemId &system, const std::string &key, bool hidden) override;

    patsgui::GameDetail detail(const patsgui::GameRef &game) override;
    patsgui::LaunchResult launch(const patsgui::GameRef &game, const std::string &versionId = std::string()) override;

    patsgui::ArcadeScanState arcadeScan() override;
    void startArcadeScan() override;
    void cancelArcadeScan() override;

    patsgui::DiscStatus disc() override;
    patsgui::DiscStatus discPeek() override;
    patsgui::Art discArt(patsgui::ArtSize size) override;
    patsgui::Art discScreenshot(int index, patsgui::ArtSize size) override;
    void startDisc() override;
    void rescanDisc() override;
    void reloadDiscArt() override;
    void cancelDiscLaunch() override;
    patsgui::DiscBackupPlan backupPlan() override;
    bool startBackup(const std::string &targetId) override;
    patsgui::DiscBackupState backupState() override;
    void cancelBackup() override;
    void clearBackup() override;
    bool standingDown() const override { return context_.standDown; }

    // What a refresh of one game over the API needs to know about it (bridge/GameRefreshJob.h). False when the library does not list the file.
    struct RefreshTarget {
        std::string systemKey, gamePath, name, infoKey, screenshotKey, romName;
        bool hasCover = false;
    };
    bool refreshTarget(const std::string &systemName, const std::string &path, RefreshTarget &out);
    // Makes `files` the game's screenshots and drops the pictures held of the old ones.
    bool setScreenshotsFromFiles(const RefreshTarget &target, const std::vector<std::string> &files);
    void gameDataChanged() { ++revision_; }   // information of a game changed on the card: draw it anew
    bool discTabAvailable() override { return discTabAvailable_; }

private:
    bool computeDiscTabAvailable() const;
    patsgui::Art coverArt(const patsgui::GameRef &game, patsgui::ArtSize size, bool priority);   // gameArt without the setting
    const GameSystem *system(const patsgui::SystemId &id) const;
    const Game *findGame(const GameSystem &system, const std::string &path) const;
    patsgui::GameInfo info(const GameSystem &system, const Game &game) const;
    bool organize() const;
    std::string coreFileOf(const std::string &mraPath) const;   // from the .mra itself
    const ArcadeEntry *arcadeFor(const std::string &path) const;
    const ArcadeEntry *arcadeFor(const Game &game) const;
    void fillArcade(patsgui::GameInfo &info, const std::string &path) const;
    // A list across systems and/or filtered by the arcade check: (system index, game index) pairs in
    // title order, built once and cached. nullptr when the plain per-system list applies.
    struct Item { size_t system; size_t index; };
    const std::vector<Item> *itemsFor(const patsgui::SystemId &scope, patsgui::Works filter);
    const Game &gameAt(const Item &item) const;
    void dropCaches();
    void warmSystemIcons(float deltaSeconds);
    // Game info: one small file per system and source (libretro facts, LaunchBox facts and rating), read the first time a game of the
    // system asks. metaOf() joins them: libretro's values first, LaunchBox fills what is empty and alone gives the rating.
    struct SystemMeta {
        LibretroMetadata libretro;
        LaunchBoxMetadata launchBox;
        size_t size() const { return libretro.size() + launchBox.size(); }
    };
    const SystemMeta &metaFor(const GameSystem &system) const;
    bool metaOf(const GameSystem &system, const Game &game, GameMeta &out) const;
    bool passesFilter(const GameSystem &system, const Game &game) const;
    bool matches(const GameSystem &system, const Game &game, const patsgui::FilterField *skip) const;
    // Classic Home's group lookup and tiles (see the favorites and recents section of the .cpp).
    const Game *groupFor(const GameSystem &system, const std::string &path);
    // The cover files to try for a game: its own first, then those of the other versions of its group. A group is shown by the path of its first
    // version, which may be one without a cover (an MSU-1 patched ROM added later sorts before the plain one that has it).
    std::vector<std::string> coverCandidates(const GameSystem &sys, const std::string &path, ArtworkVariant variant);
    std::vector<patsgui::GameInfo> resolveStored(const std::vector<FavoriteEntry> &entries);
    std::vector<std::string> pathsOfGame(const patsgui::GameRef &ref);
    const std::vector<patsgui::GameInfo> &userListGames(const Playlists::List &list);
    patsgui::GameInfo homeInfo(const GameSystem &system, const std::string &path, const Game *group, const std::string &stored);

    // Pictures: a converted copy per request, bounded; Classic's ImageCache does the decoding.
    patsgui::Art artFor(const std::string &key, const std::vector<std::string> &candidates, int w, int h,
                        bool priority, int fit = 0);   // fit > 0: scale a larger picture once, at load, to fit this many px
    static ui::ImagePtr convert(const Image &image);

    void stepCounts();
    bool screenshotTimedOut() const;
    bool backgroundShot(const Game &game, const patsgui::GameRef &ref);
    void stepArcade();
    void stepSearch();
    void stepDiscLaunch();
    void pollDisc();

    Context &context_;
    // A user list's resolved games, built once per change (cleared with the other caches and when the list or the library changes).
    std::map<std::string, std::pair<unsigned, std::vector<patsgui::GameInfo>>> listGames_;
    uint64_t revision_ = 1;
    struct BoxartUsable { bool usable = false; std::chrono::steady_clock::time_point at; };
    std::map<std::string, BoxartUsable> boxartUsable_;   // per system: whether a source could offer covers (asked again after a few seconds)
    BoxartChooser::Snapshot boxartSnapshot_;
    std::map<std::string, ui::ImagePtr> boxartThumbs_;   // candidate id -> the picture, converted once
    patsgui::GameRef boxartGame_;
    static std::string coverBase(const GameSystem &sys, const std::string &path);
    void coverChanged(const std::string &systemName, const std::string &path);
    std::string arcadeRomName(const std::string &mraPath) const;   // the zip ScreenScraper knows an arcade game by
    bool boxartSaving_ = false;
    uint64_t previewSerial_ = 0;
    uint64_t libraryRevision_ = 0;
    uint64_t imageGeneration_ = 0;
    // System -> Download missing icons: when the set of installed system icons changes, the converted "sys|" pictures
    // (which may be a fallback icon) are dropped and the tabs ask again.
    float iconCheckTimer_ = 0.0f;
    bool iconsWarm_ = false;      // every console icon of the Systems tab is decoded and kept (or waiting longer is no use)
    float warmSeconds_ = 0.0f;
    int warmFrames_ = 0;
    float discTabTimer_ = 0.0f;
    bool discTabAvailable_ = false;   // Classic's App::visibleTabs() rule, read once a second (see update())
    size_t iconsMissing_ = size_t(-1);

    std::map<std::string, int> counts_;      // system name -> games, filled one system per frame
    std::unordered_map<std::string, ui::ImagePtr> converted_;      // covers, in the framework's image type; limited
    bool artworkWasRunning_ = false;
    bool convertedFull_ = false;                                   // the limit was hit: converted_ is cleared at the next update(), not while drawing
    std::unordered_map<std::string, ui::ImagePtr> systemIcons_;    // console icons: kept for the life of the library

    // The arcade check: runs only when asked (it walks the drives), a few steps per frame.
    ArcadeScan arcadeScan_;
    size_t arcadeCounted_ = 0, arcadeWorking_ = 0;   // entries seen so far / of them "might work" (Classic's count)
    bool arcadeCancelled_ = false;   // the user stopped a running check: it is no longer stepped
    std::vector<ArcadeEntry> arcadeEntries_;
    std::unordered_map<std::string, size_t> arcadeIndex_;   // .mra path -> arcadeEntries_
    bool arcadeCollected_ = true;
    std::map<std::string, std::vector<Item>> lists_;
    mutable std::map<std::string, SystemMeta> meta_;   // by the system's database key; an empty entry = no file
    uint64_t gameInfoRevision_ = 0;
    int gameInfoPresent_ = -1;                               // -1 unknown, 0 no, 1 yes (read again when the files change)
    patsgui::GameFilter filter_;
    // The folder row: the folders of the systems asked for, and the one the list is narrowed to.
    std::map<std::string, SubFolders> folders_;
    const SubFolders &foldersFor(const GameSystem &sys);
    std::string folderSystem_, folder_;
    std::map<std::string, std::unordered_map<std::string, size_t>> groupIndex_;   // system -> path (or version path) -> index in gamesOf(system, true)

    // Search work in progress: one slot per caller (owner), so Home, Games and the Arcade list never replace
    // each other's search. Only the first unfinished slot is stepped each frame (a few milliseconds).
    struct SearchSlot {
        patsgui::SearchState state;
        std::vector<std::string> systems;
        size_t system = 0, index = 0;   // where the walk stands (slot.systems, then the system's game list)
        bool includeSystem = false;
        struct Kept { std::string title; size_t system, index; };   // a match that is among the first kMaxSearchResults by title
        std::vector<Kept> kept;
        size_t matched = 0;             // every match so far, kept or not
    };
    void stepSearchSlot(SearchSlot &slot);
    std::map<int, SearchSlot> searches_;

    // Games tab: screenshots (the service and its thread start when the first lookup is asked for) and the
    // preview picture (one image reused for every frame).
    std::unique_ptr<GameScreenshotService> ownScreenshots_;   // only when the Context has none
    GameScreenshotService *screenshots_ = nullptr;
    std::string screenshotKey_;
    ui::ImagePtr previewImage_;
    int previewRevision_ = -1;
    size_t screenshotCount_ = 0;
    int screenshotPhase_ = -1;
    std::chrono::steady_clock::time_point screenshotStarted_{};
    bool screenshotTimeoutSeen_ = false;
    std::string previewKey_;
    Game previewGame_;
    bool previewFocused_ = false;

    // Disc.
    bool discWanted_ = false;
    patsgui::DiscStatus discStatusOf(const DiscDriveService::Snapshot &drive, const DiscCoreManager::Status &cores,
                                     const DiscArtworkService::Snapshot &art) const;
    bool installerBusy_ = false;
    std::chrono::steady_clock::time_point artSearchStarted_{};
    bool artTimeoutSeen_ = false;
    bool discPolled_ = false;   // the snapshots below have been read at least once
    DiscDriveService::Snapshot discSnap_;
    DiscCoreManager::Status coreSnap_;
    DiscArtworkService::Snapshot artSnap_;
    bool launching_ = false;
    // Backup disc: the job, whether it holds the drive's polling, and when the frame loop last heard of its progress.
    DiscBackupJob backupJob_;
    bool backupHoldsDrive_ = false;
    bool backupArtPending_ = false;   // the box art of the finished backup is being fetched
    bool backupReloadPending_ = false;   // listed in the game list; the library reloads when the dialog is closed
    int backupFinishing_ = 0;   // frames left to show the message before the reload
    bool backupListed_ = false;   // the finished backup was put into the game list
    std::chrono::steady_clock::time_point backupDrawn_{};
    void stepBackup();
    uint64_t launchGeneration_ = 0, launchRevision_ = 0;
    std::chrono::steady_clock::time_point launchStarted_{};

private:
    patsgui::RetroAchievementsService *achievements_ = nullptr;
    std::map<std::string, std::string> romPaths_;   // "<system>|<path>" -> the ROM path for hashing (resolved once: reading a zip's directory is I/O)
};

