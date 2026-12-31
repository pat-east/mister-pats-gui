#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "app/Library.h"

namespace patsgui {

// Generic fake data with generated art, so tabs can be built and rendered on the host without a device.
// Titles are "Sample title 0001", systems "Example system A" and so on. Deterministic.
class SampleLibrary : public Library {
public:
    SampleLibrary();

    // Test hooks for rendering states: the disc in the drive.
    void setDisc(DiscStatus::Media media, DiscStatus::Console console = DiscStatus::Console::PlayStation);
    // Whether the Disc tab is in the tab row (the device: a drive and the Disc package are there). Default: yes.
    void setDiscTabAvailable(bool available) { discTab_ = available; }
    bool discTabAvailable() override { return discTab_; }
    void setFavorite(const GameRef &game, bool favorite) { if (favorite) favorites_.insert(key(game)); else favorites_.erase(key(game)); }

    bool standingDown() const override { return standDown_; }
    void update(float deltaSeconds) override;
    uint64_t revision() const override { return revision_; }
    void refresh() override {}
    bool isSample() const override { return true; }

    std::vector<SystemInfo> systems() override;
    std::vector<SystemCore> systemCores() override;
    std::vector<CoreChoice> coreChoices(const SystemId &system) override;
    bool chooseCore(const SystemId &system, const std::string &choiceId) override;
    void setSystemHidden(const SystemId &system, bool hidden) override;
    Art systemArt(const SystemId &system, ArtSize size) override;

    int gameCount(const SystemId &system, Works filter = Works::All) override;
    std::vector<GameInfo> games(const SystemId &system, int offset, int count, Works filter = Works::All) override;
    int jumpLetter(const SystemId &system, int fromIndex, int direction, Works filter = Works::All) override;
    // Game info: the sample games have a genre by their number (Platform, Puzzle, Sports) and every second one is for two players.
    bool gameInfoAvailable() override { return gameInfo_; }
    void setGameInfoAvailable(bool available) { gameInfo_ = available; ++revision_; }
    std::vector<FilterChoice> filterChoices(FilterField field, const SystemId &scope) override;
    GameFilter gameFilter() override { return filter_; }
    void setGameFilter(const GameFilter &filter) override { if (filter != filter_) { filter_ = filter; ++revision_; } }
    // Folders: none until a test or the renderer turns them on. The games go round "Action", "Puzzle", "Role-playing" and no folder;
    // more than three folders: "Folder 04" and so on.
    void setFolders(int count) { folderCount_ = count; lists_.clear(); ++revision_; }
    std::vector<GameFolder> gameFolders(const SystemId &system) override;
    void setGameFolder(const SystemId &system, const std::string &key) override { if (system != folderSystem_ || key != folder_) { folderSystem_ = system; folder_ = key; ++revision_; } }
    std::string gameFolder() const { return folder_; }
    std::string rememberedFolder(const SystemId &system) override { return remembered_[system]; }
    void rememberFolder(const SystemId &system, const std::string &key) override { remembered_[system] = key; }
    void setFolderHidden(const SystemId &system, const std::string &key, bool hidden) override { if (hidden) hiddenFolders_.insert(system + "/" + key); else hiddenFolders_.erase(system + "/" + key); }
    Art gameArt(const GameRef &game, ArtSize size, bool priority = false) override;
    Art gameOptionsArt(const GameRef &game, ArtSize size, bool priority = false) override;
    Art gameArtFit(const GameRef &game, int width, int height, bool priority = false, bool large = false) override;
    Art gameBackground(const GameRef &game, int width, int height) override;
    // The Interface settings that reach the covers (the real adapter reads them from Preferences): "Show box art" and
    // "Load small boxarts in grid-view". The host runner sets them from the sample Interface service.
    void setCoverSettings(bool showBoxArt, bool smallGrid) { showBoxArt_ = showBoxArt; smallGrid_ = smallGrid; }
    // Settings > Interface > "Show available descriptions in game options": a game has its description in the options only when on.
    void setShowDescriptions(bool on) { showDescriptions_ = on; }
    void setShowScreenshots(bool on) { showScreenshots_ = on; }
    bool showGameScreenshots() const override { return showScreenshots_; }
    // The sizes gameArt() was asked for since the counter was reset (a test of "Load small boxarts").
    int askedGrid = 0, askedSmall = 0;
    int arcadeView() override { return arcadeView_; }
    void setArcadeView(int view) { arcadeView_ = view; }

    std::vector<GameInfo> favorites() override;
    std::vector<GameInfo> recents() override;
    bool toggleFavorite(const GameRef &game) override;
    void removeRecent(const GameRef &game) override;
    // Game playlists (in memory; the host demo seeds two).
    std::vector<PlaylistInfo> playlists() override;
    bool hasUserPlaylists() override { return !userLists_.empty(); }
    std::vector<GameInfo> playlistGames(const std::string &list) override;
    std::vector<std::string> playlistsWithGame(const GameRef &game) override;
    PlaylistResult addToPlaylist(const GameRef &game, const std::string &list) override;
    PlaylistResult removeFromPlaylist(const GameRef &game, const std::string &list) override;
    PlaylistResult checkPlaylistName(const std::string &name, std::string &clean, const std::string &ignoreList = std::string()) override;
    PlaylistResult createPlaylist(const std::string &name, const std::string &icon, std::string &idOut) override;
    PlaylistResult renamePlaylist(const std::string &list, const std::string &name) override;
    PlaylistResult setPlaylistIcon(const std::string &list, const std::string &icon) override;
    PlaylistResult deletePlaylist(const std::string &list) override;

    void setSearch(const std::string &query, const SystemId &scope) override { setSearch(query, scope, 0); }
    SearchState searchState() override { return searchState(0); }
    void setSearch(const std::string &query, const SystemId &scope, int owner) override;
    SearchState searchState(int owner) override;
    bool matchesSearch(const std::string &title, const std::string &systemName, const std::string &query) override;

    // Games tab (additive): generated screenshots, a status-only preview, a remembered view per scope.
    ScreenshotState gameScreenshots(const GameRef &game) override;
    RaGameProgress gameAchievements(const GameRef &game, const std::string &versionId) override;
    ui::ImagePtr achievementImage(const std::string &path) override;   // sample achievements for the host runner
    Art gameScreenshot(const GameRef &game, int index, ArtSize size, bool priority = false) override;
    // A different box art: three sources answer one after the other (0.6 s, 1.2 s, 1.8 s) with two covers each; every sixth game has none.
    // Choosing one takes a second, then the game's cover is that picture (a different generated one).
    bool canChooseBoxart(const GameRef &game) override { (void)game; return boxartAvailable_; }
    void startBoxartSearch(const GameRef &game) override { boxartGame_ = game; boxartClock_ = 0; ++revision_; }
    BoxartSearch boxartSearch() override;
    void endBoxartSearch() override { boxartClock_ = -1; }
    Art boxartCandidateArt(const std::string &id) override;
    void chooseBoxart(const GameRef &game, const std::string &id) override { boxartGame_ = game; boxartChosen_ = id; boxartSaveClock_ = 0; boxartClock_ = -1; }
    BoxartSave boxartSave() override { return boxartSaveClock_ < 0 ? BoxartSave::Idle : boxartSaveClock_ < 1.0f ? BoxartSave::Saving : BoxartSave::Done; }
    void setBoxartAvailable(bool available) { boxartAvailable_ = available; ++revision_; }
    // The preview behaves like Classic's: a countdown, then a generated moving test pattern plays while a view
    // keeps calling focusPreview() every frame; a frame without the call stops it.
    void focusPreview(const GameRef &game, int slotWidth, int slotHeight) override;
    PreviewState preview() override;
    ui::ImagePtr previewFrame() override { return previewImage_; }
    uint64_t previewFrameSerial() const override { return previewSerial_; }
    int homeView() override { return homeView_; }
    void setHomeView(int view) override { homeView_ = view; }
    int gamesView(bool oneSystem) override { return gamesViews_[oneSystem ? 1 : 0]; }
    void setGamesView(bool oneSystem, int view) override { gamesViews_[oneSystem ? 1 : 0] = view; }

    GameDetail detail(const GameRef &game) override;
    LaunchResult launch(const GameRef &game, const std::string &versionId = std::string()) override;

    DiscStatus disc() override { return disc_; }
    Art discArt(ArtSize size) override;
    Art discScreenshot(int index, ArtSize size) override;
    ArcadeScanState arcadeScan() override { return scan_; }
    void startArcadeScan() override { scan_.phase = ArcadeScanState::Phase::Done; scan_.progress = 1.0f; scan_.checked = scan_.total; ++revision_; }
    // Test hook: a scan in progress (phase Running at this fraction) or idle (before it ran).
    void setArcadeScan(ArcadeScanState::Phase phase, float progress);

    void startDisc() override { standDown_ = true; }
    void rescanDisc() override {}
    void reloadDiscArt() override {}
    // Backup disc: a simulated copy of ten seconds, so the screens can be seen on the host.
    DiscBackupPlan backupPlan() override;
    bool startBackup(const std::string &targetId) override;
    DiscBackupState backupState() override;
    void cancelBackup() override { if (backup_.phase == DiscBackupState::Phase::Running) { backup_ = DiscBackupState(); backup_.phase = DiscBackupState::Phase::Cancelled; ++revision_; } }
    void clearBackup() override { backup_ = DiscBackupState(); ++revision_; }

private:
    std::vector<SystemCore> cores_;   // Settings -> Cores -> System to core association (sample data, filled on first use)
    bool discTab_ = true;
    bool standDown_ = false;   // a game or disc was started
    struct Sys { std::string id, name, group; int count; bool hidden; bool arcade; };
    static std::string key(const GameRef &g) { return g.system + "/" + g.id; }
    const Sys *find(const SystemId &id) const;
    GameInfo make(const Sys &s, int index) const;
    // The arcade check's result for a sample game: only the arcade system is checked; some games have no
    // core, no ROM zip or a bad CRC.
    bool checkedGame(const Sys &s) const { return s.arcade && scan_.phase == ArcadeScanState::Phase::Done; }
    // The games of a scope in title order (system id breaks ties); empty scope = all systems.
    struct Item { int system; int index; };
    const std::vector<Item> &list(const SystemId &scope, Works filter);
    ui::ImagePtr art(const std::string &seed, int w, int h, bool icon);

    std::vector<Sys> systems_;
    std::set<std::string> favorites_;
    std::vector<GameRef> recents_;
    struct UserList { std::string id, name, icon; std::set<std::string> keys; };
    std::vector<UserList> userLists_;   // sorted by name
    int nextListId_ = 1;
    UserList *userList(const std::string &id);
    std::map<std::string, ui::ImagePtr> artCache_;
    std::map<int, SearchState> searches_;   // one per caller (owner)
    DiscStatus disc_;
    DiscBackupState backup_;
    float backupSeconds_ = 0.0f;
    uint64_t revision_ = 1;
    bool boxartAvailable_ = true;
    GameRef boxartGame_;
    float boxartClock_ = -1, boxartSaveClock_ = -1;
    std::string boxartChosen_;
    std::map<std::string, std::string> boxartOverride_;   // game key -> the candidate id chosen for it
    uint64_t previewSerial_ = 0;
    bool previewTouched_ = false, previewActive_ = false;
    std::string previewKey_;
    float previewTime_ = 0.0f, previewFrameTime_ = 0.0f;
    int previewSlotW_ = 0, previewSlotH_ = 0;
    ui::ImagePtr previewImage_;
    void paintPreviewFrame();
    int gamesViews_[2] = {0, 0};
    bool showBoxArt_ = true, smallGrid_ = false, showDescriptions_ = false, showScreenshots_ = true;
    int arcadeView_ = 0;
    Art coverArt(const GameRef &game, ArtSize size);
    int homeView_ = 0;
    ArcadeScanState scan_;
    bool gameInfo_ = true;
    GameFilter filter_;
    int folderCount_ = 0;
    std::string folderSystem_, folder_;
    std::map<std::string, std::string> remembered_;
    std::set<std::string> hiddenFolders_;
    bool inFolder(const SystemId &system, int index) const;
    static const char *genreOf(int index) { return index % 3 == 0 ? "Platform" : index % 3 == 1 ? "Puzzle" : "Sports"; }
    std::map<std::string, std::vector<Item>> lists_;
};

}  // namespace patsgui
