#pragma once

#include <csignal>
#include <memory>
#include <string>
#include <vector>

#include "ArcadeGamesScreen.h"
#include "ArcadeSettingsScreen.h"
#include "BackupTask.h"
#include "Canvas.h"
#include "Console.h"
#include "ControllersScreen.h"
#include "DiscScreen.h"
#include "DiscArtworkService.h"
#include "GameScreenshotService.h"
#include "TheGamesDBClient.h"
#include "DiscCoreManager.h"
#include "DiscCoreInstaller.h"
#include "Framebuffer.h"
#include "GamesScreen.h"
#include "HiddenSystems.h"
#include "History.h"
#include "HomeScreen.h"
#include "Input.h"
#include "LibraryScan.h"
#include "UiSounds.h"
#include "GamePreview.h"
#include "PreviewDisplay.h"
#include "Paths.h"
#include "ScreenScraperCache.h"
#include "ScreenScraperService.h"
#include "VideoPlayer.h"
#include "MediaScraper.h"
#include "Preferences.h"
#include "ScanScreen.h"
#include "Screen.h"
#include "SettingsScreen.h"
#include "SystemVisibilityScreen.h"
#include "bridge/PatsGuiScreen.h"
#include "bridge/WireframesScreen.h"
#include "SystemIconDownload.h"
#include "TabIconDownload.h"
#include "TabIcons.h"
#include "SpaceGroteskDownload.h"
#include "SystemsScreen.h"
#include "TopBar.h"
#include "UpdateService.h"

// Owns the services, the screens and the frame loop.
class App {
public:
    // Lets a screen be driven straight from the command line, which makes it possible to
    // capture and review each view without a controller in hand.
    struct Options {
        Tab tab = Tab::Home;
        bool tabExplicit = false;    // --tab was passed; overrides the saved start tab
        GameView view = GameView::Grid;
        bool viewExplicit = false;   // --view was passed; overrides the saved default view
        std::string system;      // empty picks the first one with games
        int exitAfterFrames = 0; // 0 runs until stopped
        bool readInput = true;   // open the input devices at all
        bool exclusive = true;   // GUI owns controller input until exit or core handoff
        std::string dumpPath;    // writes the finished canvas here before exiting
        bool launchNow = false;  // starts the preselected game right away
        bool dryRun = false;     // builds the MGL and prints it instead of loading the core
        bool stats = false;      // reports where frame time is spent
        bool incremental = true; // redraw and transfer only what changed
        bool wizard = true;      // offer to build the database when there is none
        bool scanOnly = false;   // build the database, report, and exit
        bool boxartOnly = false;   // --boxart-only: the new GUI's game lists show only games that have box art (for screenshots)
        bool classic = false;    // start in the Classic GUI instead of the new GUI (--classic): for tests and comparison

        // Button presses fed to the interface before anything else, so a screen that takes a
        // few presses to reach can be captured without a controller in hand. Comma separated:
        // up down left right confirm back select fav view prev next jumpprev jumpnext, wait:N for
        // N frames. Includes select for the selected game's action menu. See --press.
        std::string script;

        // Diagnostic: an artificial pause on the splash screen before anything else runs, to
        // test whether boxart missing right after boot is a drive-not-ready-yet problem. 0
        // skips it. Off by default under --frames/--no-input, so headless tests stay fast.
        int splashMs = 0;
    };

    App();
    bool initialize(const Options &options);
    int run();
    void stop() { running_ = false; }
    void requestStopFromSignal() { signalStopRequested_ = 1; }

    // Asks for the next finished frame to be written out. Called from a signal
    // handler, so it only sets a flag; the work happens in the frame loop.
    void requestScreenshot() { screenshotRequested_ = 1; }

    static constexpr const char *kScreenshotPath = "/tmp/mister-gui-shot.raw";

    // Tells the patched Main_MiSTer not to relaunch this GUI, so the stock menu underneath
    // stays on screen instead of being covered again a few seconds later. Lives in /tmp, so
    // a reboot is what brings the GUI back.
    static constexpr const char *kSuspendMarkerPath = "/tmp/mister-pat-suspend-gui";

private:
    Screen *activeScreen();
    void dispatch(Action action);
    void selectTab(Tab tab);
    void renderBackground(Canvas &target);
    void renderBottomBar(const Rect &area);
    void reloadLibrary();
    void openScan(bool firstRun);
    void openArtwork();
    void startAssetDownload();
    std::string assetDownloadStatus() const;
    void closeScan();
    void openVisibility();
    void openWireframes();
    void closeWireframes();
    void openPatsGui(bool atStart = false);
    void closePatsGui();
    void closeVisibility();
    void openControllers();
    void closeControllers();
    void openArcadeSettings();
    void closeArcadeSettings();
    void openArcadeGames();
    void closeArcadeGames();
    void toggleGamesTab();
    void toggleArcadeTab();
    bool arcadeTabShown() const;
    bool tabNavigationAvailable() const;
    std::vector<Tab> visibleTabs() const;
    void cycleDefaultView();
    void startMisterCore();
    void rebootMister();
    void removePinnedVersion();
    void restartMisterAfterUpdate(bool removePin);
    void writeCanvas(const std::string &path);
    void runScript();
    void openGameActions();
    void openGameVersionChooser(const GameSystem &system, const Game &game);
    void renderGameActions();
    void activateSpaceGrotesk();
    std::string spaceGroteskStatus() const;

    std::string version;     // Version string to display in bottom bar

    ConsoleGuard console_;
    Framebuffer framebuffer_;
    std::unique_ptr<Canvas> canvas_;
    std::unique_ptr<Canvas> background_;   // prepared once, restored from per frame
    std::unique_ptr<Theme> theme_;

    Library library_;
    Favorites favorites_;
    Launcher launcher_;
    DiscDriveService discDrive_;
    DiscCoreManager discCores_;
    TheGamesDBClient theGamesDB_;
    DiscArtworkService discArtwork_;
    GameScreenshotService gameScreenshots_;
    ScreenScraperCache screenScraperCache_{MISTER_PAT_ROOT "/screenscraper"};
    ScreenScraperService screenScraper_{screenScraperCache_};
    VideoPlayer videoPlayer_;
    GamePreview gamePreview_;
    PreviewDisplay gameOptionsPreview_{gamePreview_};   // the preview in the Game options panel
    DiscCoreInstaller discCoreInstaller_;
    DiscCoreManager::Status discCoreStatus_;
    float discCoreRefreshTimer_ = 0.0f;
    float framebufferWatchTimer_ = 0.0f;
    long framebufferResCount_ = -1;
    int framebufferResLogged_ = 0;
    ImageCache images_;
    Icons icons_;
    std::unique_ptr<SystemIconDownload> systemIconDownload_;
    TabIcons tabIcons_;
    std::unique_ptr<TabIconDownload> tabIconDownload_;
    bool assetsDownloadActive_ = false;
    SpaceGroteskDownload spaceGroteskDownload_;
    History history_;
    HiddenSystems hiddenSystems_;
    Preferences preferences_;
    BackupTask backupTask_;
    BackupTask::State backupStateReported_ = BackupTask::State::Idle;
    std::unique_ptr<Context> context_;

    Input input_;
    Screen *favoriteHoldScreen_ = nullptr;
    std::string favoriteHoldPath_;
    Screen *removeHoldScreen_ = nullptr;
    std::string removeHoldPath_;
    TopBar topBar_;
    Tab tab_ = Tab::Home;

    std::unique_ptr<SystemsScreen> systemsScreen_;
    std::unique_ptr<HomeScreen> homeScreen_;
    std::unique_ptr<GamesScreen> gamesScreen_;   // per-system detail view
    std::unique_ptr<GamesScreen> arcadeLibraryScreen_; // Arcade tab, with its own search state
    std::unique_ptr<GamesScreen> allGamesScreen_;// the Games tab: the whole library at once
    bool arcadeScreenDirty_ = true;
    std::unique_ptr<GamesScreen> favoritesScreen_;
    std::unique_ptr<SettingsScreen> settingsScreen_;
    std::unique_ptr<DiscScreen> discScreen_;
    std::unique_ptr<ScanScreen> scanScreen_;
    std::unique_ptr<SystemVisibilityScreen> visibilityScreen_;
    std::unique_ptr<WireframesScreen> wireframesScreen_;
    std::unique_ptr<PatsGuiScreen> patsGuiScreen_;
    std::unique_ptr<ControllersScreen> controllersScreen_;
    std::unique_ptr<ArcadeSettingsScreen> arcadeSettingsScreen_;
    std::unique_ptr<ArcadeGamesScreen> arcadeGamesScreen_;
    bool gameActionsActive_ = false;
    int gameActionCursor_ = 0;
    int gameVersionScroll_ = 0;
    int gameActionSelectedVersion_ = 0;
    int gameActionScreenshotCursor_ = 0;
    bool gameActionScreenshotReady_ = false;
    bool gameActionScreenshotOverlay_ = false;
    std::vector<std::string> gameActionScreenshotPaths_;
    const GameSystem *gameActionSystem_ = nullptr;
    Game gameActionGame_;

    // One group's games are an ordinary GamesScreen over a copy of the Arcade system whose
    // database key names the group's list. Kept here so the pointer GamesScreen holds stays
    // valid for as long as it is showing; it is a copy of Arcade, not a system of its own,
    // so a favourite or history entry made from it still files under "Arcade".

    LibraryScan scan_;
    MediaScraper scraper_;
    UpdateService updateService_;
    UpdateSnapshot updateSnapshot_;
    float updateCheckDelay_ = 8.0f;
    bool autoCheckDecisionMade_ = false;
    bool scanActive_ = false;     // the database wizard owns the screen
    bool visibilityActive_ = false; // the show/hide list owns the screen
    bool wireframesActive_ = false; // the UI framework demo owns the whole screen
    bool patsGuiActive_ = false;    // the new GUI on the framework owns the whole screen
    bool takeoverErrorShown_ = false;   // the error dialog is painted over the open takeover (Wireframes, new GUI)
    std::string takeoverErrorKey_;      // its title and text, to repaint when they change
    bool controllersActive_ = false; // Settings -> Controllers owns the screen
    bool arcadeSettingsActive_ = false; // Settings -> Manage Arcade owns the screen
    bool arcadeGamesActive_ = false;    // ...-> Arcade Games owns the screen, on top of that
    int controllersViewId_ = -1;   // last view of the Controllers screen that was drawn
    bool detailActive_ = false;   // a system was opened from the systems tab
    bool needsFullRedraw_ = true; // set on start and whenever the screen changes
    float idleSeconds_ = 0.0f;
    bool screensaverActive_ = false;
    bool screensaverDrawn_ = false;
    bool screensaverNeedsBlackout_ = false;
    float screensaverArtTimer_ = 0.0f;
    float screensaverArtLoadTimer_ = 0.0f;
    bool screensaverArtPending_ = false;
    int screensaverFailures_ = 0;   // covers in a row that did not load
    float screensaverArtAge_ = 0.0f;       // seconds since the current cover was placed
    bool screensaverCollageDone_ = true;   // the collage cover has finished fading in
    ImagePtr screensaverUnder_;            // collage: the pixels under the cover that is fading in
    struct SaverSystem {                   // every game of one system, for an even random choice
        size_t index;                      // position in library_.systems()
        std::vector<std::string> paths;
    };
    std::vector<SaverSystem> screensaverGames_;
    size_t screensaverTotal_ = 0;
    std::vector<std::string> screensaverArtCandidates_;
    ImagePtr screensaverArt_;
    Rect screensaverArtRect_{};
    float screensaverStartX_ = 0.0f, screensaverStartY_ = 0.0f;   // where the slideshow cover began
    float screensaverVx_ = 0.0f, screensaverVy_ = 0.0f;           // its drift, pixels per second
    Rect screensaverDrawnRect_{};                                  // where it was drawn last frame
    std::vector<uint32_t> screensaverPrepared_;   // the slideshow cover, rounded and on black, ready to copy
    unsigned screensaverSeed_ = 1;

    Options options_;
    bool running_ = false;
    bool tabSoundsReady_ = false;
    volatile sig_atomic_t signalStopRequested_ = 0;
    volatile sig_atomic_t screenshotRequested_ = 0;

    std::vector<std::string> script_;   // Options::script, split; consumed from the front
    size_t scriptPosition_ = 0;
    int scriptWait_ = 0;

    int64_t backgroundMs_ = 0;
    int64_t chromeMs_ = 0;
    int64_t screenMs_ = 0;
    int64_t presentMs_ = 0;
};
