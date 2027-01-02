#include "api/ApiControl.h"
#include "App.h"
#include "DiscBackup.h"
#include "AttractStarter.h"
#include "ArtworkIndex.h"
#include "ButtonLabels.h"
#include "DebugLog.h"
#include "Storage.h"
#include "db/Database.h"
#include "db/Cache.h"
#include "SpaceGroteskDownload.h"
#include "bridge/HostScreens.h"
#include "bridge/ImageConvert.h"
#include "bridge/LineSqueeze.h"
#include "Version.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/reboot.h>
#include <unistd.h>

namespace {

// "boxart" is the one-cover slideshow (kept under its old name so saved settings still work);
// "boxart-collage" keeps every cover on screen.
bool isBoxartSaver(const std::string &style) { return style == "boxart" || style == "boxart-collage"; }

constexpr int kTargetFrameMs = 33;   // ~30 fps; the CPU renders every pixel in software

// Diagnostic for docs/ISSUES.md ("Home is blank after a cold start"): the MiSTer_fb kernel
// module counts every mode it applies, and Main_MiSTer re-applies it at moments we do not
// control. Reading the counter is a sysfs read in kernel memory — no storage access.
long readFramebufferResCount() {
    std::FILE *file = std::fopen("/sys/module/MiSTer_fb/parameters/res_count", "r");
    if (!file) return -1;
    long value = -1;
    if (std::fscanf(file, "%ld", &value) != 1) value = -1;
    std::fclose(file);
    return value;
}

// Seconds since boot, the same clock as the [ ... ] stamps in dmesg.
double uptimeSeconds() {
    std::FILE *file = std::fopen("/proc/uptime", "r");
    if (!file) return -1.0;
    double value = -1.0;
    if (std::fscanf(file, "%lf", &value) != 1) value = -1.0;
    std::fclose(file);
    return value;
}

// Every box-art directory of every system, once each, in library order.
std::vector<std::string> artworkDirectories(const std::vector<GameSystem> &systems) {
    std::vector<std::string> directories;
    for (const GameSystem &system : systems)
        for (const std::string &directory : system.mediaDirs)
            if (std::find(directories.begin(), directories.end(), directory) == directories.end())
                directories.push_back(directory);
    return directories;
}

} // namespace

App::App()
    : discArtwork_(theGamesDB_), gameScreenshots_(theGamesDB_),
      gamePreview_(screenScraper_, videoPlayer_, preferences_) {}

bool App::initialize(const Options &options) {
    options_ = options;
    screensaverSeed_ = unsigned(nowMs()) ^ unsigned(getpid());
    discDrive_.start();

    DebugLog::info(std::string("starting mister-gui v") + kDisplayVersion);

    if (!framebuffer_.open()) {
        DebugLog::error("could not open the framebuffer, giving up");
        return false;
    }
    DebugLog::info("framebuffer: " + framebuffer_.describe());
    if (options_.virtualWidth > 0 && options_.virtualHeight > 0) {
        framebuffer_.setVirtualSize(options_.virtualWidth, options_.virtualHeight);
        DebugLog::info("drawing for a virtual screen of " + std::to_string(options_.virtualWidth) + "x" + std::to_string(options_.virtualHeight));
    }

    // Grab pads before the splash can show anything they type into the MiSTer terminal or
    // OSD. This is released automatically on exit, and explicitly on the core handoff below.
    if (options_.readInput) {
        if (!capturing()) console_.acquire();
        input_.setExclusive(options_.exclusive);
        input_.rescan();
    }

    // Listing icon filenames is cheap; their PNG data is decoded only after the initial splash
    // wait, and is cached at the Systems tile size before the screen can be opened.
    icons_.load();
    tabIcons_.refresh();
    storage::repairDatabase();
    storage::latch();   // whether the database is used is decided here, for this run
    preferences_.load();
    coreAssociations_.load();
    library_.setCoreAssociations(&coreAssociations_);
    setFaceButtonStyle(preferences_.faceButtonStyle());
    input_.setConfirmOnRight(preferences_.confirmOnRight());
    if (options_.splashMs > 0) {
        HostScreens::splash(framebuffer_, preferences_, options_.splashMs,
                     [this](const std::function<void(float)> &progress) {
                         // The stages and their share of the bar (what the log shows: loading about a second, the groups, the cover index the most).
                         progress(0.0f);
                         const int64_t t0 = nowMs();
                         library_.load();
                         const int64_t t1 = nowMs();
                         progress(0.25f);
                         if (preferences_.organizeGameVersions())
                             library_.prepareGameCache(true, [&](float p) { progress(0.25f + 0.30f * p); });
                         const int64_t t2 = nowMs();
                         progress(0.55f);
                         // Load the saved box-art index, or scan the folders while the splash
                         // is still up when no usable index exists.
                         const auto directories = artworkDirectories(library_.systems());
                         if (!ArtworkIndex::instance().loadPersistent(directories))
                             ArtworkIndex::instance().build(directories, true);
                         const int64_t t3 = nowMs();
                         progress(1.0f);
                         DebugLog::info("boot: splash task: library " + std::to_string(t1 - t0) + " ms, version groups " + std::to_string(t2 - t1) +
                                        " ms, cover index " + std::to_string(t3 - t2) + " ms");
                         db::cache::persist();   // after the first start of a release, or a changed library; else nothing to write
                     });
        if (preferences_.startSoundEnabled()) UiSounds::play();
    } else {
        library_.load();
        if (preferences_.organizeGameVersions()) library_.prepareGameCache();
        const auto directories = artworkDirectories(library_.systems());
        if (!ArtworkIndex::instance().loadPersistent(directories))
            ArtworkIndex::instance().build(directories, true);
    }

    systemIconDownload_ = std::make_unique<SystemIconDownload>(icons_);
    tabIconDownload_ = std::make_unique<TabIconDownload>(tabIcons_);

    favorites_.load();
    history_.load();
    DebugLog::info(library_.usingSqlite() ? "library: SQLite side" : "library: flat-file side");
    AttractStarter::importPlayed(history_, library_);   // a game kept with Start in the attract mode joins the history
    api::ApiControl().ensureRunning();   // api.txt says on (a reboot, or a service that ended): the API comes back
    hiddenSystems_.load();
    updateService_.initializeLocalState();
    updateSnapshot_ = updateService_.snapshot();

    context_ = std::make_unique<Context>(library_, favorites_, launcher_, images_,
                                        icons_, history_, hiddenSystems_, preferences_, discDrive_,
                                        discCores_, discArtwork_, theGamesDB_, discCoreInstaller_,
                                        gamePreview_);
    context_->playlists.load();
    context_->input = &input_;
    context_->gameScreenshots = &gameScreenshots_;
    screenScraper_.setReferenceLookup([](const std::string &path) {   // which game of ScreenScraper the user says a file is
        ScreenScraperService::Reference out;
        db::Database *database = storage::useSqlite() ? storage::database() : nullptr;
        if (!database) return out;
        const std::string ref = db::gameRef(*database, path, "screenscraper");   // "75:120704" or "none"
        out.none = ref == "none";
        const size_t colon = ref.find(':');
        if (colon == std::string::npos) return out;
        out.platformId = std::atoi(ref.c_str());
        out.gameId = std::atoll(ref.c_str() + colon + 1);
        return out;
    });
    theGamesDB_.setReferenceLookup([](const std::string &path) {
        db::Database *database = storage::useSqlite() ? storage::database() : nullptr;
        return database ? db::gameRef(*database, path, "thegamesdb") : std::string();
    });
    {   // the box art picker asks the same sources as the box art run
        BoxartChooser::Sources sources;
        sources.theGamesDb = &theGamesDB_;
        sources.screenScraper = &screenScraper_;
        sources.screenScraperEnabled = [this] { return preferences_.screenScraperEnabled(); };
        sources.screenScraperRegion = [this] { return preferences_.screenScraperRegion(); };
        boxartChooser_.reset(new BoxartChooser(sources));
        context_->boxartChooser = boxartChooser_.get();
    }
    // What the new GUI's Settings adapters (src/host/bridge/settings/) use of App (Context::settingsHost).
    context_->settingsHost.captureMode = capturing();   // a screenshot copy: developer mode stays off
    context_->settingsHost.scan = &scan_;
    scan_.skipArcadeVerification = [this] { return preferences_.skipArcadeVerification(); };
    context_->settingsHost.scraper = &scraper_;
    {   // Where a cover comes from when libretro has none: TheGamesDB (the user's key), then ScreenScraper.fr (the user's account, the switch on)
        MediaScraper::Fallbacks fallbacks;
        fallbacks.theGamesDb = &theGamesDB_;
        fallbacks.screenScraper = &screenScraper_;
        fallbacks.theGamesDbBoxart = [this] { return preferences_.theGamesDbBoxart(); };
        fallbacks.screenScraperEnabled = [this] { return preferences_.screenScraperEnabled(); };
        fallbacks.screenScraperRegion = [this] { return preferences_.screenScraperRegion(); };
        scraper_.setFallbacks(fallbacks);
    }
    context_->settingsHost.gameInfo = &gameInfo_;
    context_->settingsHost.updates = &updateService_;
    context_->settingsHost.backup = &backupTask_;
    context_->settingsHost.input = &input_;
    context_->settingsHost.reloadLibrary = [this] { reloadLibrary(); };
    context_->settingsHost.reloadLibraryLater = [this] { reloadLibraryLater(); };
    context_->settingsHost.startMisterCore = [this] { startMisterCore(); };
    context_->settingsHost.startUpdateCheck = [this] { autoCheckDecisionMade_ = true; updateService_.startCheck(false); };
    context_->settingsHost.startAssetDownload = [this] { startAssetDownload(); };
    context_->settingsHost.assetDownloadStatus = [this] { return assetDownloadStatus(); };
    context_->settingsHost.activateSpaceGrotesk = [this] { activateSpaceGrotesk(); };
    context_->settingsHost.spaceGroteskStatus = [this] { return spaceGroteskStatus(); };
    context_->settingsHost.openWireframes = [this] { openWireframes(); };
    context_->settingsHost.framebufferInfo = [this] { return framebuffer_.describe(); };
    context_->settingsHost.rebootMister = [this](std::string &error) {   // App::rebootMister() with the reason returned
        if (updateService_.commitRunning()) return true;
        ::sync();
        if (::reboot(RB_AUTOBOOT) != 0) { error = std::strerror(errno); return false; }
        return true;
    };
    context_->settingsHost.startBackup = [this] {
        if (!backupTask_.start()) return false;
        backupStateReported_ = BackupTask::State::Idle;
        return true;
    };
    context_->settingsHost.backupUnreported = [this] {
        const BackupTask::State state = backupTask_.snapshot().state;
        return state != backupStateReported_ && state != BackupTask::State::Running;
    };
    context_->settingsHost.acknowledgeBackup = [this] { backupStateReported_ = backupTask_.snapshot().state; };
    context_->settingsHost.assetDownloadRunning = [this] { return assetsDownloadActive_; };
    context_->settingsHost.assetDownloadFailed = [this] {
        return (systemIconDownload_ && systemIconDownload_->state() == SystemIconDownload::State::Failed) ||
               (tabIconDownload_ && tabIconDownload_->state() == TabIconDownload::State::Failed);
    };
    context_->settingsHost.assetDownloadError = [this] {
        return systemIconDownload_ && systemIconDownload_->state() == SystemIconDownload::State::Failed
                   ? systemIconDownload_->error() : (tabIconDownload_ ? tabIconDownload_->error() : std::string());
    };
    context_->settingsHost.assetsMissing = [this] {
        return int(icons_.missingBitmaps().size() + tabIcons_.missingFiles().size());
    };
    context_->settingsHost.spaceGroteskRunning = [this] { return spaceGroteskDownload_.running(); };
    context_->settingsHost.spaceGroteskFailed = [this] { return spaceGroteskDownload_.state() == SpaceGroteskDownload::State::Failed; };
    context_->settingsHost.spaceGroteskError = [this] { return spaceGroteskDownload_.error(); };
    context_->onGameVersionSettingChanged = [this] { needsFullRedraw_ = true; };
    context_->onThemeChanged = [this] { needsFullRedraw_ = true; };

    wireframesScreen_ = std::make_unique<WireframesScreen>(*context_, [this] { closeWireframes(); });
    // Back on the shell does nothing (patsgui::handle); the screen asks to close only when the application should end.
    patsGuiScreen_ = std::make_unique<PatsGuiScreen>(*context_, [this] { stop(); });

    launcher_.setDryRun(options_.dryRun);
    context_->onlyWithBoxart = options_.boxartOnly;

    // Offer first-use guidance once. Skipping it is remembered, so an empty library does not
    // trap the user in the guide on every later boot; the full scan remains in Settings.
    bool firstRunInNewGui = false;
    if (options_.wizard && !preferences_.onboardingComplete()) {
        if (library_.usingDatabase() && !preferences_.onboardingStarted()) {
            // A library already present on an older installation is evidence that this is
            // not its first setup. Do not interrupt existing users with a new welcome flow.
            preferences_.setOnboardingComplete(true);
        } else {
            preferences_.setOnboardingStarted(true);
            firstRunInNewGui = true;   // the guide is a flow of the new GUI (src/app/FirstRun.h)
        }
    }

    openPatsGui(true);
    if (firstRunInNewGui) patsGuiScreen_->startFirstRun();
    else if (storage::migrationPending()) patsGuiScreen_->startMigration();

    {
        std::string token;
        for (char c : options_.script + ",") {
            if (c == ',') {
                if (!token.empty()) script_.push_back(token);
                token.clear();
            } else if (c != ' ') {
                token.push_back(c);
            }
        }
    }

    return true;
}

bool App::attractBlocked() const {
    const UpdatePhase phase = updateSnapshot_.phase;
    const bool updating = phase == UpdatePhase::Confirming || phase == UpdatePhase::Downloading || phase == UpdatePhase::Verifying ||
                          phase == UpdatePhase::Installing || phase == UpdatePhase::RestartRequired;
    return scan_.running() || scraper_.running() || gameInfo_.running() || assetsDownloadActive_ || spaceGroteskDownload_.running() ||
           backupTask_.snapshot().state == BackupTask::State::Running || discCoreInstaller_.busy() || updating ||
           context_->errorActive || context_->anyJobBusy();
}

bool App::startAttract() {
    AttractStarter starter(library_, favorites_, context_->playlists, history_, launcher_);
    AttractStarter::Settings settings;
    settings.source = preferences_.attractSource();
    settings.gameMinutes = preferences_.attractGameMinutes();
    settings.confirmOnRight = preferences_.confirmOnRight();
    gamePreview_.update(0.0f, true);   // a running preview video stops before the screen goes
    if (!starter.start(settings)) {
        DebugLog::warn("attract: not started: " + starter.error());
        return false;
    }
    context_->standDown = true;   // the loop ends the GUI and hands the devices back, as for any game; the helper loads the first game
    return true;
}

// The saved version groups of a system (GameLibrary::gamesOf, in the cache database) are NOT deleted here any more: each carries a fingerprint of its
// system's list of paths and is used again only when that is unchanged, so a reload after adding a few games rebuilds the groups of the systems that changed
// and takes the others as saved. (Deleting all of them made every reload group all 23 systems anew.) "Reload saved game list" in Settings still clears
// them, as the explicit "start over".
void App::reloadLibrary() {
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    auto since = [](Clock::time_point from) { return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count()); };
    library_.load();
    const long long loadMs = since(started);
    ++context_->libraryRevision;
    // The folders may have changed: rebuild in the background and save the finished index.
    ArtworkIndex::instance().buildAsync(artworkDirectories(library_.systems()));
    const auto groupsStarted = Clock::now();
    if (preferences_.organizeGameVersions()) library_.prepareGameCache();
    const long long groupsMs = since(groupsStarted);
    favorites_.load();
    context_->playlists.load();
    history_.load();
    char line[200];
    std::snprintf(line, sizeof(line), "reload: library %lld ms, version groups %lld ms, in all %lld ms", loadMs, groupsMs, since(started));
    DebugLog::info(line);
}

void App::reloadLibraryLater() {
    if (reloadFrames_ > 0) return;
    context_->notify("Loading your library\xE2\x80\xA6 The screen stands still for a few seconds.", 30.0f);
    reloadFrames_ = 3;
}

void App::startAssetDownload() {
    if (assetsDownloadActive_) {
        context_->notify("An icon download is already running.");
        return;
    }

    const bool systemStarted = systemIconDownload_ && systemIconDownload_->start();
    const bool tabsStarted = tabIconDownload_ && tabIconDownload_->start();
    assetsDownloadActive_ = (systemIconDownload_ && systemIconDownload_->running()) ||
                            (tabIconDownload_ && tabIconDownload_->running());
    if (assetsDownloadActive_) {
        context_->notify("Downloading missing console and navigation icons…", 4.0f);
    } else if (!systemStarted || !tabsStarted) {
        const std::string error = !systemStarted && systemIconDownload_
            ? systemIconDownload_->error() : tabIconDownload_->error();
        context_->notify(error, 8.0f);
    } else {
        context_->notify("All console and navigation icons are ready.");
    }
}

std::string App::assetDownloadStatus() const {
    if (assetsDownloadActive_) return "Downloading icons…";
    if ((systemIconDownload_ && systemIconDownload_->state() == SystemIconDownload::State::Failed) ||
        (tabIconDownload_ && tabIconDownload_->state() == TabIconDownload::State::Failed))
        return "Try download again";
    const size_t missing = icons_.missingBitmaps().size() + tabIcons_.missingFiles().size();
    return missing ? std::to_string(missing) + " icons missing" : "All icons ready";
}

std::string App::spaceGroteskStatus() const {
    if (spaceGroteskDownload_.running()) return spaceGroteskDownload_.status();
    if (!SpaceGroteskDownload::available())
        return spaceGroteskDownload_.state() == SpaceGroteskDownload::State::Failed
                   ? std::string("Try font download again") : std::string("Download font");
    return preferences_.useSpaceGrotesk() ? "On" : "Off";
}

void App::activateSpaceGrotesk() {
    if (spaceGroteskDownload_.running()) {
        context_->notify(spaceGroteskDownload_.status());
        return;
    }
    if (SpaceGroteskDownload::available()) {
        const bool enabled = !preferences_.useSpaceGrotesk();
        preferences_.setUseSpaceGrotesk(enabled);
        needsFullRedraw_ = true;
        context_->notify(enabled ? "Space Grotesk font enabled" : "Space Grotesk font disabled");
        return;
    }
    if (!spaceGroteskDownload_.start()) {
        context_->notify(spaceGroteskDownload_.error(), 6.0f);
        return;
    }
    if (spaceGroteskDownload_.state() == SpaceGroteskDownload::State::Done) {
        preferences_.setUseSpaceGrotesk(true);
        needsFullRedraw_ = true;
    } else {
        context_->notify("Downloading the Space Grotesk font…", 4.0f);
    }
}

void App::openWireframes() {
    wireframesScreen_->open();
    wireframesActive_ = true;
    needsFullRedraw_ = true;
}

void App::closeWireframes() {
    wireframesActive_ = false;
    needsFullRedraw_ = true;
}

void App::openPatsGui(bool atStart) {
    context_->settingsHost.rawInputWanted = false;
    patsGuiScreen_->open(atStart);
    patsGuiActive_ = true;
    needsFullRedraw_ = true;
}

void App::startMisterCore() {
    if (updateService_.commitRunning()) return;
    // The patched Main_MiSTer relaunches this GUI a few seconds after it exits; the marker
    // tells it to leave the stock menu on screen instead. See App.h for the path.
    FILE *marker = std::fopen(kSuspendMarkerPath, "w");
    if (marker) std::fclose(marker);
    // The patched Main_MiSTer runs the GUI like a script on the framebuffer terminal: when the GUI ends, that terminal (the empty
    // console) stays on screen until a key is pressed, and the key then opens the Scripts menu. Asking Main_MiSTer to load its
    // menu core first closes the OSD and shows the menu (owner request; to be confirmed on the device: if the console still
    // shows, the proper fix is in the Main_MiSTer patch).
    {
        const int fifo = ::open(Launcher::kCommandFifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fifo >= 0) {
            static const char command[] = "load_core /media/fat/menu.rbf\n";
            const ssize_t ignored = ::write(fifo, command, sizeof(command) - 1);
            (void)ignored;
            ::close(fifo);
        }
    }
    stop();
}

void App::rebootMister() {
    if (updateService_.commitRunning()) return;
    ::sync();
    if (::reboot(RB_AUTOBOOT) != 0)
        context_->showError("Cannot restart MiSTer", std::strerror(errno));
}

void App::restartMisterAfterUpdate(bool removePin) {
    std::string error;
    if (!updateService_.prepareRestart(removePin, error)) {
        context_->showError("Cannot restart MiSTer", error);
        return;
    }
    ::sync();
    if (::reboot(RB_AUTOBOOT) != 0)
        context_->showError("Cannot restart MiSTer", std::strerror(errno));
}

void App::removePinnedVersion() {
    std::string error;
    if (!updateService_.removePinnedVersion(error))
        context_->showError("Cannot remove version pin", error);
}

// The picture of the screen that owns the display (the framework demo while it is open, else the new GUI): the canvas the
// host presents and draws its overlays on. Null until that screen has drawn its first frame.
ui::Canvas *App::surface() {
    if (wireframesActive_) return wireframesScreen_->hasCanvas() ? &wireframesScreen_->canvas() : nullptr;
    return patsGuiScreen_->hasCanvas() ? &patsGuiScreen_->canvas() : nullptr;
}

// The error dialog over the active screen's picture, in the look that screen uses.
void App::drawErrorOver(ui::Canvas &canvas) {
    if (wireframesActive_)
        HostScreens::drawError(canvas, wireframesScreen_->theme(), wireframesScreen_->regularFont(),
                               wireframesScreen_->boldFont(), context_->errorTitle, context_->errorMessage);
    else
        HostScreens::drawError(canvas, patsGuiScreen_->theme(), patsGuiScreen_->regularFont(),
                               patsGuiScreen_->boldFont(), context_->errorTitle, context_->errorMessage);
}

// Draws the active screen completely into its canvas (the base the overlays go on).
void App::renderActiveWhole() {
    std::vector<ui::Rect> regions;
    if (wireframesActive_) wireframesScreen_->renderFull(framebuffer_.width(), framebuffer_.height(), true);
    else patsGuiScreen_->renderFull(framebuffer_.width(), framebuffer_.height(), true, regions);
}

Screen *App::activeScreen() {
    if (wireframesActive_) return wireframesScreen_.get();
    return patsGuiScreen_.get();
}

void App::runScript() {
    if (scriptWait_ > 0) { --scriptWait_; return; }

    while (scriptPosition_ < script_.size()) {
        const std::string &token = script_[scriptPosition_++];

        if (token.compare(0, 5, "wait:") == 0) {
            scriptWait_ = std::atoi(token.c_str() + 5);
            return;
        }
        // Screenshot session (--shots): "reset" is the state after a fresh start (start tab, no page or dialog open, nothing selected), "shot:NAME"
        // writes the canvas of the frame drawn from here on.
        if (!options_.shotsDir.empty()) {
            if (token == "reset") {
                context_->errorActive = false;
                openPatsGui(true);
                return;
            }
            if (token.compare(0, 5, "shot:") == 0) {
                pendingShot_ = token.substr(5);
                return;
            }
        }

        static const struct { const char *name; Action action; } kNames[] = {
            {"up", Action::Up},           {"down", Action::Down},
            {"left", Action::Left},       {"right", Action::Right},
            {"confirm", Action::Confirm}, {"back", Action::Back},
            {"select", Action::Select},
            {"menu", Action::MenuChord},
            {"start", Action::Start},
            {"fav", Action::ToggleFavorite}, {"view", Action::CycleView}, {"x", Action::FaceXPress},
            {"prev", Action::TabPrev},    {"next", Action::TabNext},
            {"jumpprev", Action::JumpPrev}, {"jumpnext", Action::JumpNext},
        };
        for (const auto &entry : kNames)
            if (token == entry.name) { dispatch(entry.action); break; }

        // One press per frame, so each has its effect applied before the next arrives.
        return;
    }
    // The list is done: a session ends after the last picture was written (the frame of "shot:" has been drawn by now).
    if (!options_.shotsDir.empty() && pendingShot_.empty()) stop();
}

void App::writePendingShot() {
    if (pendingShot_.empty()) return;
    if (ui::Canvas *canvas = surface()) writeCanvas(*canvas, options_.shotsDir + "/" + pendingShot_ + ".raw");
    pendingShot_.clear();
}

void App::dispatch(Action action) {
    switch (action) {
    case Action::Up: case Action::Down: case Action::Left: case Action::Right:
    case Action::JumpPrev: case Action::JumpNext:
        if (preferences_.menuSoundsEnabled()) UiSounds::playNavigation();
        break;
    default:
        break;
    }
    // Start usually shares Confirm's action. Search fields reserve it for submitting queries.
    // An error dialog is dismissed with Start as with A, also over a screen that keeps Start for itself.
    if (action == Action::Start && (context_->errorActive || !activeScreen()->usesStartAction()))
        action = Action::Confirm;
    if (action == Action::Quit) DebugLog::warn("input: quit action received");
    if (updateService_.commitRunning() &&
        (action == Action::Quit || action == Action::Confirm || action == Action::Start)) return;
    const UpdatePhase updatePhase = updateService_.snapshot().phase;
    // The new GUI shows the confirmation itself (Settings > Updates) and receives its input; Quit still ends the install.
    if (updatePhase == UpdatePhase::Confirming && action == Action::Quit) {
        updateService_.cancelBeforeCommit();
        stop();
        return;
    }
    if ((updatePhase == UpdatePhase::Downloading || updatePhase == UpdatePhase::Verifying) &&
        action == Action::Back) {
        updateService_.cancelBeforeCommit();
        return;
    }

    // Above everything: an error is raised specifically because something needs the user's attention before anything else
    // proceeds. Quit is the one action that still goes through: it should never be the one thing an error dialog blocks.
    if (context_->errorActive) {
        if (action == Action::Quit) { stop(); return; }
        if (action == Action::Confirm || action == Action::Back) {
            context_->errorActive = false;
            needsFullRedraw_ = true;
        }
        return;
    }

    // The UI framework demo owns the whole screen and the controller while it is open; otherwise the new GUI does.
    if (action == Action::Quit) { stop(); return; }
    activeScreen()->handle(action);
}

void App::writeCanvas(const ui::Canvas &canvas, const std::string &path) {
    FILE *out = std::fopen(path.c_str(), "wb");
    if (!out) {
        std::printf("app: cannot write %s\n", path.c_str());
        return;
    }

    for (int y = 0; y < canvas.height(); ++y)
        std::fwrite(canvas.row(y), 4, size_t(canvas.width()), out);
    std::fclose(out);

    std::printf("app: canvas written to %s (%dx%d)\n", path.c_str(), canvas.width(), canvas.height());
    std::fflush(stdout);
}

int App::run() {
    running_ = true;
    DebugLog::info("run: entering frame loop");
    int64_t previous = nowMs();
    int64_t rescanAt = previous + 1000;
    int frame = 0;
    int passes = 0;

    while (running_) {
        if (signalStopRequested_) { running_ = false; break; }
        const int64_t frameStart = nowMs();
        const float dt = float(frameStart - previous) / 1000.0f;
        previous = frameStart;

        if (options_.readInput && frameStart >= rescanAt) {
            input_.rescan();
            rescanAt = frameStart + 1000;
        }

        runScript();

        // The button-mapping wizard's capture step reads raw evdev state directly and must be the only thing that gets to
        // interpret a press while it is doing that; poll() itself still has to run every frame (it notices a disconnect
        // and re-opens a replacement device), only dispatching what it returns is skipped.
        const bool suppressActions = context_->settingsHost.rawInputWanted;
        input_.setTextMode(!suppressActions && activeScreen()->wantsText());   // a physical keyboard types while a keyboard is open
        // What was pressed while the GUI was still starting is dropped: there was nothing on the screen to press it for. Twice: before the
        // first frame is drawn, and again for what arrived while it was.
        if (passes < 2) { ++passes; input_.discardPending(); }
        std::vector<Action> actions = input_.poll(kTargetFrameMs);
        if (!actions.empty()) {
            idleSeconds_ = 0.0f;
            if (screensaverActive_) {
                screensaverActive_ = false;
                screensaverDrawn_ = false;
                screensaverArt_.reset();
                screensaverUnder_.reset();
                std::vector<SaverSystem>().swap(screensaverGames_);   // give the memory back
                screensaverTotal_ = 0;
                needsFullRedraw_ = true;
                actions.clear();
            }
        } else {
            idleSeconds_ += dt;
        }
        if (!suppressActions) {
            if (input_.favoriteHoldActive()) {
                Screen *screen = activeScreen();
                const std::string path = screen->favoritePath();
                if (path.empty() ||
                    (favoriteHoldScreen_ &&
                     (favoriteHoldScreen_ != screen || favoriteHoldPath_ != path))) {
                    input_.cancelFavoriteHold();
                } else if (!favoriteHoldScreen_) {
                    favoriteHoldScreen_ = screen;
                    favoriteHoldPath_ = path;
                }
            }

            // The B hold: only a press that began on a game in Recently played counts, and only
            // while that very game stays selected. The first frame decides: B pressed on another
            // tab (which Back sends Home) never turns into a removal.
            if (input_.removeHoldActive()) {
                Screen *screen = activeScreen();
                const std::string path = screen->removablePath();
                if (path.empty() ||
                    (removeHoldScreen_ && (removeHoldScreen_ != screen || removeHoldPath_ != path))) {
                    input_.cancelRemoveHold();
                } else if (!removeHoldScreen_) {
                    removeHoldScreen_ = screen;
                    removeHoldPath_ = path;
                }
            }

            for (Action action : actions) {
                if (action == Action::RemoveRecent) {
                    if (removeHoldScreen_ == activeScreen() && !removeHoldPath_.empty() &&
                        removeHoldPath_ == activeScreen()->removablePath())
                        dispatch(action);
                } else if (action == Action::ToggleFavorite) {
                    // The input layer emits this only after 2 seconds. Check the exact
                    // selected path again before a removal can happen.
                    if (favoriteHoldScreen_ == activeScreen() &&
                        !favoriteHoldPath_.empty() &&
                        favoriteHoldPath_ == activeScreen()->favoritePath())
                        dispatch(action);
                } else {
                    dispatch(action);
                    if (favoriteHoldScreen_ &&
                        (favoriteHoldScreen_ != activeScreen() ||
                         favoriteHoldPath_ != activeScreen()->favoritePath()))
                        input_.cancelFavoriteHold();
                }
            }
        } else {
            input_.cancelFavoriteHold();
            input_.cancelRemoveHold();
        }
        if (!input_.removeHoldActive()) {
            removeHoldScreen_ = nullptr;
            removeHoldPath_.clear();
        }
        if (!input_.favoriteHoldActive()) {
            favoriteHoldScreen_ = nullptr;
            favoriteHoldPath_.clear();
        }
        if (!running_) break;
        if (signalStopRequested_) { running_ = false; break; }

        // A core was started: hand the devices and the console straight back.
        if (context_->standDown && !options_.shotsDir.empty()) {
            // A screenshot session (--shots) takes many pictures in one run: a game that a key press "started" (dry run, nothing was sent) must not
            // end it. The picture goes on; the history entry the launch wrote is put back by tools/dev/screenshot.sh.
            context_->standDown = false;
            std::printf("app: a launch in a screenshot session, ignored\n");
        }
        if (context_->standDown) {
            if (preferences_.menuSoundsEnabled()) UiSounds::playGameLaunch();
            input_.releaseAll();
            console_.release();
            DebugLog::info("run: handed control to a core");
            std::printf("app: standing down, a core was started\n");
            break;
        }

        // One system per frame while scanning, one game per frame while fetching artwork.
        // Pacing the work this way is what keeps the interface alive and stops the drive
        // being hammered flat out.
        if (scan_.running()) scan_.step();
        else if (scraper_.running()) {
            // A game whose covers are already there costs a few lookups in memory, so many of them fit in one frame: steps follow each other
            // for a short time budget (a fetch or a lookup on the network ends it at once, being slow itself). One game per frame made
            // 11000 games a matter of minutes even when nothing was to do.
            const auto begin = std::chrono::steady_clock::now();
            do {
                scraper_.step();
            } while (scraper_.running() && std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(15));
        }
        else if (gameInfo_.running()) gameInfo_.step();
        else if (assetsDownloadActive_) {
            if (systemIconDownload_ && systemIconDownload_->running())
                systemIconDownload_->step();
            else if (tabIconDownload_ && tabIconDownload_->running())
                tabIconDownload_->step();
            if ((!systemIconDownload_ || !systemIconDownload_->running()) &&
                (!tabIconDownload_ || !tabIconDownload_->running())) {
                assetsDownloadActive_ = false;
                needsFullRedraw_ = true;
                const bool failed =
                    (systemIconDownload_ && systemIconDownload_->state() == SystemIconDownload::State::Failed) ||
                    (tabIconDownload_ && tabIconDownload_->state() == TabIconDownload::State::Failed);
                if (failed) {
                    const std::string error = systemIconDownload_ &&
                        systemIconDownload_->state() == SystemIconDownload::State::Failed
                        ? systemIconDownload_->error() : tabIconDownload_->error();
                    context_->notify(error, 8.0f);
                } else {
                    context_->notify("All console and navigation icons are ready.", 6.0f);
                }
            }
        }
        else if (spaceGroteskDownload_.running()) {
            spaceGroteskDownload_.step();
            if (!spaceGroteskDownload_.running()) {
                needsFullRedraw_ = true;
                if (spaceGroteskDownload_.state() == SpaceGroteskDownload::State::Done) {
                    preferences_.setUseSpaceGrotesk(true);
                                context_->notify("Space Grotesk font installed and enabled", 6.0f);
                } else {
                    context_->notify(spaceGroteskDownload_.error(), 8.0f);
                }
            }
        }

        if (!autoCheckDecisionMade_) {
            updateCheckDelay_ -= dt;
            if (updateCheckDelay_ <= 0.0f) {
                autoCheckDecisionMade_ = true;
                if (preferences_.checkForUpdates()) updateService_.startCheck(true);
            }
        }
        updateSnapshot_ = updateService_.snapshot();

        // Check for framebuffer mode changes every two seconds. MiSTer_fb can clear the
        // framebuffer when Main_MiSTer reapplies the mode, so request one full redraw for
        // each observed counter change. Updating the saved count below prevents repeated
        // redraws while the counter stays unchanged. Diagnostic logging remains bounded.
        framebufferWatchTimer_ -= dt;
        if (framebufferWatchTimer_ <= 0.0f) {
            framebufferWatchTimer_ = 2.0f;
            const long count = readFramebufferResCount();
            if (count >= 0 && count != framebufferResCount_) {
                if (framebufferResCount_ >= 0) needsFullRedraw_ = true;
                if (framebufferResLogged_ < 20) {
                    ++framebufferResLogged_;
                    char message[160];
                    std::snprintf(message, sizeof(message),
                                  "framebuffer: MiSTer_fb res_count %ld -> %ld (kernel uptime %.1f s)",
                                  framebufferResCount_, count, uptimeSeconds());
                    DebugLog::info(message);
                }
                framebufferResCount_ = count;
            }
        }
        // A 15 kHz screen (240 lines): a pixel is twice as high as it is wide. The GUI is laid out for twice the lines and squeezed
        // (PatsGuiScreen); the screensaver draws on the squeezed picture itself, so it sizes in 480-line terms and halves its covers' height.
        const bool halfLines = framebuffer_.height() <= lines240::kMaxFramebufferLines;
        const int screenHeight = halfLines ? framebuffer_.height() * 2 : framebuffer_.height();
        const auto px = [screenHeight](int design) {   // design pixels (1080p) to real pixels
            const int scaled = int(long(design) * screenHeight / 1080);
            return (design > 0 && scaled < 1) ? 1 : scaled;
        };
        if (reloadFrames_ > 0 && --reloadFrames_ == 0) {   // the message has been drawn: now the reload
            reloadLibrary();
            context_->messageTimer = 0.0f;
            context_->notify("Your library is up to date.", 3.0f);
        }
        // The day's copy of the database, at a quiet moment (docs/DATABASE.md, section 9).
        if (databaseBackupWait_ > 0.0f) databaseBackupWait_ -= dt;
        else if (idleSeconds_ >= 10.0f && !capturing() && storage::useSqlite() && !attractBlocked()) {
            std::function<std::vector<std::string>()> toUsb;
            if (preferences_.backupToUsb()) toUsb = [] {
                std::vector<std::string> folders;
                for (const discbackup::Volume &volume : discbackup::usbVolumes()) folders.push_back(volume.path + "/mister-pat-backups/database");
                return folders;
            };
            databaseBackup_.start(storage::kDatabaseFile, toUsb);
            databaseBackupWait_ = 60.0f;
        }
        // Fingerprints of the library's files, while nobody touches a button (docs/CURATION.md, 3.8).
        hashJob_.update(idleSeconds_ >= 10.0f && !capturing() && storage::useSqlite() && !attractBlocked(), dt, storage::kDatabaseFile);
        if (attractNextTry_ > 0.0f) attractNextTry_ -= dt;
        if (!screensaverActive_ && preferences_.screensaverDelay() > 0 &&
            idleSeconds_ >= preferences_.screensaverDelay() && preferences_.screensaverStyle() == "attract") {
            // The attract mode starts real games, which ends the GUI: never while a job runs, and not again for a while after a failure.
            if (attractNextTry_ <= 0.0f) {
                if (attractBlocked()) attractNextTry_ = 30.0f;
                else if (!startAttract()) attractNextTry_ = 300.0f;
            }
        } else if (!screensaverActive_ && preferences_.screensaverDelay() > 0 &&
            idleSeconds_ >= preferences_.screensaverDelay()) {
            screensaverActive_ = true;
            screensaverDrawn_ = false;
            screensaverArt_.reset();
            screensaverArtTimer_ = 0.0f;
            screensaverArtPending_ = false;
            screensaverNeedsBlackout_ = true;
            screensaverUnder_.reset();
            screensaverCollageDone_ = true;
            screensaverArtAge_ = 0.0f;
            screensaverFailures_ = 0;
        }
        activeScreen()->update(dt);
        // The video preview follows the screen's selection and stops when nothing selects a game
        // this frame (a dialog) or the screensaver has the screen.
        gamePreview_.update(dt, screensaverActive_ || context_->errorActive);
        if (context_->messageTimer > 0.0f) context_->messageTimer -= dt;
        const auto backup = backupTask_.snapshot();
        if (backup.state != backupStateReported_ && backup.state != BackupTask::State::Running) {
            backupStateReported_ = backup.state;
            if (backup.state == BackupTask::State::Complete) {
                const size_t slash = backup.path.find_last_of('/');
                const std::string folder = slash == std::string::npos
                                               ? std::string("USB backup folder")
                                               : backup.path.substr(0, slash);
                context_->notify("Backup saved to " + folder, 10.0f);
            }
            else if (backup.state == BackupTask::State::Failed)
                context_->showError("Backup not created",
                                    "No settings were changed. Connect one writable USB drive and try again.");
        }

        // Measured on the device against a real scraped cover: ~22ms to decode, well down
        // from the ~47ms a full-size PNG cost before the scraper started shrinking and
        // re-encoding artwork as JPEG. 32ms reliably fits two decodes into one frame instead
        // of the one the old, PNG-sized budget allowed, which is what "successive loading"
        // actually feels like while browsing a freshly opened system.
        images_.beginFrame(32);

        ui::Canvas *const saverCanvas = surface();   // null before the first frame: the saver cannot start by then
        if (screensaverActive_ && saverCanvas && isBoxartSaver(preferences_.screensaverStyle())) {
            ui::Canvas &canvas = *saverCanvas;
            // Two styles. The slideshow shows one large cover at a time and fades it in and out.
            // The collage shows many smaller covers that fade in, pile up and stay.
            // In both, a cover is drawn at its own size (the prepared 1080p variant, aspect ratio
            // kept), never stretched, at a random spot that keeps it fully on screen.
            const bool collage = preferences_.screensaverStyle() == "boxart-collage";
            const ArtworkVariant variant = collage ? ArtworkVariant::Grid : ArtworkVariant::Detail;
            const ArtworkBounds bounds = artworkBounds(variant);
            const int requestW = px(bounds.width);
            const int requestH = px(bounds.height);
            const float coverSeconds = collage ? 1.5f : 6.0f;   // slideshow: whole life of a cover

            // The cover as the framework's image (a copy, once per cover): null while it is still loading.
            const auto loadCover = [&]() -> ui::ImagePtr {
                const ImagePtr image = images_.requestAsyncCandidates(screensaverArtCandidates_, requestW, requestH);
                if (!image) return ui::ImagePtr();
                ui::ImagePtr cover = toUiImage(*image);
                if (halfLines && cover && cover->valid() && cover->height() >= 2) {
                    // Half the height for the squeezed picture, so the cover keeps its proportions on the television.
                    ui::Canvas flat(cover->width(), cover->height() / 2);
                    flat.clear(ui::Color::rgb(0x000000));
                    flat.drawImage(*cover, flat.bounds(), 255, 0);
                    auto out = std::make_shared<ui::Image>(flat.width(), flat.height());
                    for (int y = 0; y < flat.height(); ++y) std::memcpy(out->row(y), flat.row(y), size_t(flat.width()) * 4);
                    cover = out;
                }
                return cover;
            };

            const auto nextRandom = [this]() {
                screensaverSeed_ = screensaverSeed_ * 1664525u + 1013904223u;
                return screensaverSeed_ >> 8;
            };
            const auto placeArt = [&]() {
                const int w = screensaverArt_->width(), h = screensaverArt_->height();
                const int margin = px(40);
                const int maxX = std::max(margin, canvas.width() - w - margin);
                const int maxY = std::max(margin, canvas.height() - h - margin);
                screensaverArtRect_ = {margin + int(nextRandom() % unsigned(maxX - margin + 1)),
                                       margin + int(nextRandom() % unsigned(maxY - margin + 1)), w, h};
                screensaverArtAge_ = 0.0f;
                screensaverCollageDone_ = false;
                screensaverDrawnRect_ = ui::Rect{};
                // The slideshow cover drifts slowly and steadily in one direction while it is shown.
                screensaverStartX_ = float(screensaverArtRect_.x);
                screensaverStartY_ = float(screensaverArtRect_.y);
                screensaverVx_ = screensaverVy_ = 0.0f;
                screensaverPrepared_.clear();
                if (!collage) {
                    // The cover with its rounded corners on black, drawn once, so that while it
                    // drifts every frame only copies finished pixels (about 1 ms instead of a
                    // per-pixel blend of the whole cover).
                    ui::Canvas prepared(w, h);
                    prepared.clear(ui::Color::rgb(0x000000));
                    prepared.drawImage(*screensaverArt_, ui::Rect{0, 0, w, h}, 255, px(12));
                    screensaverPrepared_.assign(prepared.row(0), prepared.row(0) + size_t(w) * size_t(h));
                    const float speed = float(px(16));            // design pixels per second
                    const float angle = float(nextRandom() % 3600) / 10.0f * 0.0174533f;
                    float vx = std::cos(angle) * speed, vy = std::sin(angle) * speed;
                    const float travel = 6.0f;                           // seconds on screen
                    const auto inside = [&](float x, float y) {
                        return x >= float(margin) && x <= float(maxX) && y >= float(margin) &&
                               y <= float(maxY);
                    };
                    // Turn around if the drift would carry the cover off the screen; stand still
                    // if it cannot drift either way (a cover as large as the screen).
                    if (!inside(screensaverStartX_ + vx * travel, screensaverStartY_ + vy * travel)) {
                        vx = -vx;
                        vy = -vy;
                        if (!inside(screensaverStartX_ + vx * travel, screensaverStartY_ + vy * travel)) {
                            if (!inside(screensaverStartX_ + vx * travel, screensaverStartY_)) vx = 0.0f;
                            if (!inside(screensaverStartX_, screensaverStartY_ + vy * travel)) vy = 0.0f;
                        }
                    }
                    screensaverVx_ = vx;
                    screensaverVy_ = vy;
                }
                if (collage) {
                    // What is under the new cover, so it can fade in over it frame after frame.
                    const ui::Rect r = screensaverArtRect_.intersect(canvas.bounds());
                    auto under = std::make_shared<ui::Image>(r.w, r.h);
                    // The very first cover is placed before the screen is blacked out, so the
                    // canvas still shows the interface: its background is plain black.
                    const bool blackFirst = !screensaverDrawn_ || screensaverNeedsBlackout_;
                    for (int y = 0; y < r.h; ++y) {
                        uint32_t *row = under->row(y);
                        if (blackFirst) {
                            for (int x = 0; x < r.w; ++x) row[x] = 0xFF000000u;
                        } else {
                            std::memcpy(row, canvas.row(r.y + y) + r.x, size_t(r.w) * 4);
                        }
                    }
                    screensaverUnder_ = under;
                }
            };
            // A random game, equally likely for every game in the library, whose cover file is
            // known to exist. The artwork index answers from memory, so no storage is touched.
            // (Choosing a system first and then a game, as before, showed the only game of a small
            // system as often as one of thousands; choosing any game mostly hit games without a
            // cover and left the screen black.)
            const auto chooseCover = [&]() {
                const auto &systems = library_.systems();
                if (screensaverGames_.empty()) {
                    screensaverTotal_ = 0;
                    for (size_t i = 0; i < systems.size(); ++i) {
                        std::vector<std::string> paths = library_.pathsOf(systems[i]);
                        if (paths.empty()) continue;
                        screensaverTotal_ += paths.size();
                        screensaverGames_.push_back({i, std::move(paths)});
                    }
                }
                if (screensaverTotal_ == 0) return false;
                std::vector<std::string> unjudged;   // covers the index could not judge
                for (int attempt = 0; attempt < 60; ++attempt) {
                    size_t pick = size_t((uint64_t(nextRandom()) << 24 | nextRandom()) % screensaverTotal_);
                    for (const SaverSystem &entry : screensaverGames_) {
                        if (pick >= entry.paths.size()) { pick -= entry.paths.size(); continue; }
                        if (entry.index >= systems.size()) break;
                        Game game = GameLibrary::makeGame(systems[entry.index], entry.paths[pick], variant);
                        bool present = false, unknown = false;
                        for (const std::string &candidate : game.boxartCandidates) {
                            const ArtworkIndex::Presence known = ArtworkIndex::instance().lookup(candidate);
                            if (known == ArtworkIndex::Presence::Present) { present = true; break; }
                            if (known == ArtworkIndex::Presence::Unknown) unknown = true;
                        }
                        if (present) {
                            screensaverArtCandidates_ = std::move(game.boxartCandidates);
                            return true;
                        }
                        if (unknown && unjudged.empty()) unjudged = game.boxartCandidates;
                        break;
                    }
                }
                if (unjudged.empty()) return false;
                screensaverArtCandidates_ = std::move(unjudged);
                return true;
            };

            screensaverArtTimer_ -= dt;
            screensaverArtAge_ += dt;
            if (screensaverArtPending_) {
                screensaverArtLoadTimer_ += dt;
                screensaverArt_ = loadCover();
                if (screensaverArt_) {
                    screensaverArtPending_ = false;
                    screensaverArtTimer_ = coverSeconds;
                    screensaverFailures_ = 0;
                    placeArt();
                } else if (screensaverArtLoadTimer_ >= 3.0f ||
                           !images_.isPendingCandidates(screensaverArtCandidates_, requestW, requestH)) {
                    // This cover cannot be loaded (it failed, or it took too long). Try another one
                    // at once; only after several failures in a row wait, so a broken library
                    // cannot spin here.
                    screensaverArtPending_ = false;
                    screensaverArtTimer_ = ++screensaverFailures_ >= 5 ? 10.0f : 0.0f;
                }
            } else if (screensaverArtTimer_ <= 0.0f) {
                if (!collage) {
                    if (screensaverArt_) screensaverNeedsBlackout_ = true;
                    screensaverArt_.reset();
                }
                if (chooseCover()) {
                    screensaverArt_ = loadCover();
                    if (screensaverArt_) {
                        screensaverArtTimer_ = coverSeconds;
                        screensaverFailures_ = 0;
                        placeArt();
                    } else {
                        screensaverArtPending_ = true;
                        screensaverArtLoadTimer_ = 0.0f;
                    }
                } else {
                    screensaverArtTimer_ = 5.0f;   // no cover found: look again in a moment
                }
            }
        }

        if (screensaverActive_ && saverCanvas) {
            ui::Canvas &canvas = *saverCanvas;
            canvas.clearDamage();
            const bool fullSaver = !screensaverDrawn_;
            if ((!screensaverDrawn_ || screensaverNeedsBlackout_) &&
                isBoxartSaver(preferences_.screensaverStyle())) {
                canvas.clear(ui::Color::rgb(0x000000));
                screensaverNeedsBlackout_ = false;
            }
            if (preferences_.screensaverStyle() == "dimmed") {
                if (!screensaverDrawn_) {
                    if (needsFullRedraw_ || !options_.incremental || context_->errorActive) {
                        // The takeover repaints itself, its own bars included.
                        renderActiveWhole();
                        if (context_->errorActive) drawErrorOver(canvas);
                    }
                    canvas.fillRect(canvas.bounds(), ui::Color::rgb(0x000000).withAlpha(190));
                }
            } else if (screensaverArt_) {
                // A true fade: the cover is blended over what is under it (black for the slideshow,
                // the covers already on screen for the collage), not dissolved into scattered dots.
                const bool collage = preferences_.screensaverStyle() == "boxart-collage";
                float level = 1.0f;   // 0 = invisible, 1 = fully shown
                if (collage) {
                    level = std::min(1.0f, screensaverArtAge_ / 0.6f);   // fades in, then stays
                } else {
                    const float elapsed = 6.0f - screensaverArtTimer_;
                    level = elapsed < 0.8f ? elapsed / 0.8f
                            : elapsed > 5.2f ? (6.0f - elapsed) / 0.8f : 1.0f;
                }
                level = std::max(0.0f, std::min(1.0f, level));
                if (!collage) {
                    // Slow, steady drift: where the cover is now, from where it started.
                    const float seconds = std::max(0.0f, std::min(6.0f, 6.0f - screensaverArtTimer_));
                    ui::Rect target = screensaverArtRect_;
                    target.x = int(screensaverStartX_ + screensaverVx_ * seconds + 0.5f);
                    target.y = int(screensaverStartY_ + screensaverVy_ * seconds + 0.5f);
                    ui::Rect clear = target;
                    if (!screensaverDrawnRect_.empty()) {
                        const int x0 = std::min(clear.x, screensaverDrawnRect_.x);
                        const int y0 = std::min(clear.y, screensaverDrawnRect_.y);
                        const int x1 = std::max(clear.right(), screensaverDrawnRect_.right());
                        const int y1 = std::max(clear.bottom(), screensaverDrawnRect_.bottom());
                        clear = ui::Rect{x0, y0, x1 - x0, y1 - y0};
                    }
                    const bool settled = level >= 1.0f && !screensaverDrawnRect_.empty() &&
                        screensaverPrepared_.size() == size_t(target.w) * size_t(target.h);
                    if (settled) {
                        // Fully visible: copy the prepared pixels, then black out only the thin
                        // strips the cover has left (it moves a pixel or two per frame).
                        canvas.blit(screensaverPrepared_.data(), target.w, target.h, target.x, target.y);
                        const auto black = [&](ui::Rect strip) {
                            if (strip.w > 0 && strip.h > 0) canvas.fillRect(strip, ui::Color::rgb(0x000000));
                        };
                        black({clear.x, clear.y, clear.w, target.y - clear.y});                    // above
                        black({clear.x, target.bottom(), clear.w, clear.bottom() - target.bottom()}); // below
                        black({clear.x, target.y, target.x - clear.x, target.h});                  // left
                        black({target.right(), target.y, clear.right() - target.right(), target.h}); // right
                    } else {
                        // Fading in or out (or the first frame): the blended draw over black.
                        canvas.fillRect(clear, ui::Color::rgb(0x000000));
                        canvas.drawImage(*screensaverArt_, target, uint8_t(level * 255.0f + 0.5f),
                                           px(12));
                    }
                    screensaverDrawnRect_ = target;
                } else if (!screensaverCollageDone_) {
                    if (screensaverUnder_)
                        canvas.drawImage(*screensaverUnder_, screensaverArtRect_, 255, 0);
                    else
                        canvas.fillRect(screensaverArtRect_, ui::Color::rgb(0x000000));
                    canvas.drawImage(*screensaverArt_, screensaverArtRect_,
                                       uint8_t(level * 255.0f + 0.5f), px(12));
                    if (level >= 1.0f) screensaverCollageDone_ = true;
                }
            }
            if (fullSaver || !canvas.damage().empty()) framebuffer_.present(canvas);
            screensaverDrawn_ = true;
            needsFullRedraw_ = false;
            if (options_.exitAfterFrames > 0 && ++frame >= options_.exitAfterFrames) break;
            continue;
        }

        // A takeover draws the whole screen itself. The order is the order of dispatch() and activeScreen(): the
        // framework demo first (it can be opened from inside the new GUI, which then waits underneath).
        if (wireframesActive_ || patsGuiActive_) {
            // The error dialog (Context::showError) is drawn over a takeover too: dispatch() already sends the input to
            // it first. It is painted once when it appears or changes and left alone until dismissed.
            if (context_->errorActive) {
                const std::string key = context_->errorTitle + '\n' + context_->errorMessage;
                if (!takeoverErrorShown_ || key != takeoverErrorKey_ || needsFullRedraw_) {
                    renderActiveWhole();
                    ui::Canvas &canvas = *surface();
                    drawErrorOver(canvas);
                    framebuffer_.present(canvas);
                    takeoverErrorShown_ = true;
                    takeoverErrorKey_ = key;
                    needsFullRedraw_ = false;
                }
                writePendingShot();
                if (options_.exitAfterFrames > 0 && ++frame >= options_.exitAfterFrames) break;
                continue;
            }
            takeoverErrorShown_ = false;
            if (wireframesActive_) {
                // The demo draws the whole screen itself (its own bars); the GUI's chrome is skipped.
                if (wireframesScreen_->renderFull(framebuffer_.width(), framebuffer_.height(), needsFullRedraw_))
                    framebuffer_.present(wireframesScreen_->canvas());
            } else {
                std::vector<ui::Rect> regions;
                // A video-only frame leaves just the video rectangle: only that is presented.
                const auto presentStart = std::chrono::steady_clock::now();
                const PatsGuiScreen::Presentation what = patsGuiScreen_->renderFull(
                    framebuffer_.width(), framebuffer_.height(), needsFullRedraw_, regions);
                if (what == PatsGuiScreen::Presentation::Whole) framebuffer_.present(patsGuiScreen_->canvas());
                else if (what == PatsGuiScreen::Presentation::Regions && !regions.empty())
                    framebuffer_.present(patsGuiScreen_->canvas(), regions);
                if (what == PatsGuiScreen::Presentation::Whole ||
                    (what == PatsGuiScreen::Presentation::Regions && !regions.empty()))
                    patsGuiScreen_->notePresent(std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - presentStart).count());
            }
            needsFullRedraw_ = false;
            writePendingShot();
            if (screenshotRequested_) {
                screenshotRequested_ = 0;
                if (ui::Canvas *canvas = surface()) writeCanvas(*canvas, kScreenshotPath);
            }
            if (options_.exitAfterFrames > 0 && ++frame >= options_.exitAfterFrames) break;
            continue;
        }

        // Not reachable while the new GUI is the only GUI; show it again rather than draw nothing.
        openPatsGui();
    }

    if (!options_.dumpPath.empty()) {
        if (ui::Canvas *canvas = surface()) writeCanvas(*canvas, options_.dumpPath);
    }

    updateService_.shutdown();
    console_.release();
    DebugLog::warn("run: exited without a fatal signal");
    return 0;
}
