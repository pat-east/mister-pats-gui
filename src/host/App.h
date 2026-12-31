#pragma once

#include <csignal>
#include <memory>
#include <string>
#include <vector>

#include "BackupTask.h"
#include "CoreAssociations.h"
#include "DatabaseBackupJob.h"
#include "HashJob.h"
#include "ui-framework/render/soft/Canvas.h"
#include "Console.h"
#include "DiscArtworkService.h"
#include "GameScreenshotService.h"
#include "TheGamesDBClient.h"
#include "RommClient.h"
#include "DiscCoreManager.h"
#include "DiscCoreInstaller.h"
#include "Framebuffer.h"
#include "HiddenSystems.h"
#include "History.h"
#include "Input.h"
#include "LibraryScan.h"
#include "UiSounds.h"
#include "GamePreview.h"
#include "Paths.h"
#include "ScreenScraperCache.h"
#include "ScreenScraperService.h"
#include "VideoPlayer.h"
#include "GameInfoJob.h"
#include "MediaScraper.h"
#include "Preferences.h"
#include "Screen.h"
#include "bridge/PatsGuiScreen.h"
#include "bridge/WireframesScreen.h"
#include "SystemIconDownload.h"
#include "TabIconDownload.h"
#include "TabIcons.h"
#include "SpaceGroteskDownload.h"
#include "UpdateService.h"

// Owns the services and the frame loop that hosts the new GUI (PatsGuiScreen).
class App {
public:
    // Lets the GUI be driven from the command line, which makes it possible to capture and review a screen without a
    // controller in hand (tools/dev/shot.sh).
    struct Options {
        int exitAfterFrames = 0; // 0 runs until stopped
        bool readInput = true;   // open the input devices at all
        bool exclusive = true;   // GUI owns controller input until exit or core handoff
        std::string dumpPath;    // writes the finished canvas here before exiting
        std::string shotsDir;    // --shots DIR: a screenshot session. The --press list may hold "shot:NAME" (write DIR/NAME.raw from the
                                 // screen as it is then) and "reset" (back to the start tab, as after a fresh start); the GUI exits when the list
                                 // is done. One run takes many pictures, tools/dev/screenshot.sh --session. Off by default.
        int virtualWidth = 0, virtualHeight = 0;   // --size WxH: draw for this screen size, copy nothing to the framebuffer (screenshots of other screens)
        bool dryRun = false;     // builds the MGL and prints it instead of loading the core
        bool incremental = true; // redraw and transfer only what changed
        bool wizard = true;      // offer the first-start guide when there is no game list
        bool scanOnly = false;   // build the database, report, and exit
        bool boxartOnly = false;   // --boxart-only: the game lists show only games that have box art (for screenshots)

        // Button presses fed to the interface before anything else, so a screen that takes a
        // few presses to reach can be captured without a controller in hand. Comma separated:
        // up down left right confirm back select fav view prev next jumpprev jumpnext, wait:N for
        // N frames. See --press.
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
    void reloadLibrary();
    void reloadLibraryLater();
    int reloadFrames_ = 0;   // frames until a requested reload runs (the message is drawn meanwhile)
    void startAssetDownload();
    std::string assetDownloadStatus() const;
    void openWireframes();
    void closeWireframes();
    void openPatsGui(bool atStart = false);
    void startMisterCore();
    void rebootMister();
    void removePinnedVersion();
    void restartMisterAfterUpdate(bool removePin);
    void writeCanvas(const ui::Canvas &canvas, const std::string &path);
    ui::Canvas *surface();
    void drawErrorOver(ui::Canvas &canvas);
    void renderActiveWhole();
    void runScript();
    bool capturing() const { return !options_.dumpPath.empty() || !options_.shotsDir.empty(); }   // a screenshot copy
    void writePendingShot();   // a "shot:NAME" step waits for the frame that shows what the presses before it did
    std::string pendingShot_;
    void activateSpaceGrotesk();
    std::string spaceGroteskStatus() const;

    ConsoleGuard console_;
    Framebuffer framebuffer_;

    GameLibrary library_;
    CoreAssociations coreAssociations_{MISTER_PAT_ROOT "/core-associations.txt"};   // which core plays which system, where the user chose (GameLibrary::applyCoreAssociations)
    Favorites favorites_;
    Launcher launcher_;
    DiscDriveService discDrive_;
    DiscCoreManager discCores_;
    TheGamesDBClient theGamesDB_;
    RommClient romm_;
    DiscArtworkService discArtwork_;
    GameScreenshotService gameScreenshots_;
    ScreenScraperCache screenScraperCache_{MISTER_PAT_ROOT "/screenscraper"};
    ScreenScraperService screenScraper_{screenScraperCache_};
    VideoPlayer videoPlayer_;
    GamePreview gamePreview_;
    DiscCoreInstaller discCoreInstaller_;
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
    DatabaseBackupJob databaseBackup_;
    HashJob hashJob_;
    float databaseBackupWait_ = 0.0f;   // seconds until it is looked at again
    BackupTask::State backupStateReported_ = BackupTask::State::Idle;
    std::unique_ptr<Context> context_;

    Input input_;
    Screen *favoriteHoldScreen_ = nullptr;
    std::string favoriteHoldPath_;
    Screen *removeHoldScreen_ = nullptr;
    std::string removeHoldPath_;

    std::unique_ptr<WireframesScreen> wireframesScreen_;
    std::unique_ptr<PatsGuiScreen> patsGuiScreen_;

    LibraryScan scan_;
    MediaScraper scraper_;
    std::unique_ptr<BoxartChooser> boxartChooser_;   // after the services it asks, so it ends before them
    GameInfoJob gameInfo_;
    UpdateService updateService_;
    UpdateSnapshot updateSnapshot_;
    float updateCheckDelay_ = 8.0f;
    bool autoCheckDecisionMade_ = false;
    bool wireframesActive_ = false; // the UI framework demo owns the whole screen
    bool patsGuiActive_ = false;    // the new GUI on the framework owns the whole screen
    bool takeoverErrorShown_ = false;   // the error dialog is painted over the open takeover (Wireframes, new GUI)
    std::string takeoverErrorKey_;      // its title and text, to repaint when they change
    bool needsFullRedraw_ = true; // set on start and whenever the screen changes
    float idleSeconds_ = 0.0f;
    float attractNextTry_ = 0.0f;   // seconds until the attract mode looks again after finding something running
    bool attractBlocked() const;    // a job is running that must not be cut off by the GUI ending
    bool startAttract();            // writes the queue, starts the helper (`mister-gui --attract`) and stands down
    bool screensaverActive_ = false;
    bool screensaverDrawn_ = false;
    bool screensaverNeedsBlackout_ = false;
    float screensaverArtTimer_ = 0.0f;
    float screensaverArtLoadTimer_ = 0.0f;
    bool screensaverArtPending_ = false;
    int screensaverFailures_ = 0;   // covers in a row that did not load
    float screensaverArtAge_ = 0.0f;       // seconds since the current cover was placed
    bool screensaverCollageDone_ = true;   // the collage cover has finished fading in
    ui::ImagePtr screensaverUnder_;            // collage: the pixels under the cover that is fading in
    struct SaverSystem {                   // every game of one system, for an even random choice
        size_t index;                      // position in library_.systems()
        std::vector<std::string> paths;
    };
    std::vector<SaverSystem> screensaverGames_;
    size_t screensaverTotal_ = 0;
    std::vector<std::string> screensaverArtCandidates_;
    ui::ImagePtr screensaverArt_;
    ui::Rect screensaverArtRect_{};
    float screensaverStartX_ = 0.0f, screensaverStartY_ = 0.0f;   // where the slideshow cover began
    float screensaverVx_ = 0.0f, screensaverVy_ = 0.0f;           // its drift, pixels per second
    ui::Rect screensaverDrawnRect_{};                                  // where it was drawn last frame
    std::vector<uint32_t> screensaverPrepared_;   // the slideshow cover, rounded and on black, ready to copy
    unsigned screensaverSeed_ = 1;

    Options options_;
    bool running_ = false;
    volatile sig_atomic_t signalStopRequested_ = 0;
    volatile sig_atomic_t screenshotRequested_ = 0;

    std::vector<std::string> script_;   // Options::script, split; consumed from the front
    size_t scriptPosition_ = 0;
    int scriptWait_ = 0;
};
