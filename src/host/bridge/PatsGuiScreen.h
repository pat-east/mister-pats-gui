#pragma once

#include <functional>
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "bridge/GameMatchJob.h"
#include "bridge/GameRefreshJob.h"
#include "ResourceUsage.h"
#include "Screen.h"
#include "app/Library.h"
#include "app/Look.h"
#include "app/PatsGui.h"
#include "bridge/settings/SettingsAdapters.h"
#include "ui-framework/render/soft/Canvas.h"
#include "ui-framework/render/soft/Font.h"
#include "ui-framework/render/soft/RetainedFrame.h"

// Development tool (Settings -> Developer -> MiSTer Pats GUI (UI-Framework)): the new GUI on the UI
// framework (src/app/), hosted inside this GUI like WireframesScreen. It draws its own complete screen
// (splash with the real icon, then the main-screen layout) into the framework's canvas and Back leaves it.
class PatsGuiScreen : public Screen {
public:
    PatsGuiScreen(Context &context, std::function<void()> onClose);

    // Starts over: shows the splash, then the first tab.
    // `atStart`: the GUI is opened as the program starts (the start splash was already shown): no second splash.
    void open(bool atStart = false);
    // Opens the first-start guide (Welcome, Jump Start, overview: src/app/FirstRun.h) over the shell, in place of Classic's ScanScreen
    // first-run pages. App::init calls it right after open(true) when the guide is not complete. When it ends the screen opens again
    // (the Jump Start has just built the library the first open did not have).
    void startFirstRun();
    void startMigration();   // the library update of existing users

    void update(float deltaSeconds) override;
    // What the host has to copy to the framebuffer after renderFull().
    enum class Presentation { None, Whole, Regions };
    // Draws the screen into its own canvas (canvas(), the size of the framebuffer). Only what changed since the last frame is
    // repainted (ui::RetainedFrame: a display list compared per 32 px tile; src/app/README.md "Rendering and damage"); those
    // rectangles come back in `regions` (Regions), the host presents just them. `fullRedraw`: the host needs the whole screen
    // (something else drew on the canvas or the framebuffer): everything is repainted (Whole).
    Presentation renderFull(int width, int height, bool fullRedraw, std::vector<ui::Rect> &regions);
    // The picture and what draws it, for the host's overlays (error dialog, screensaver). Valid after the first renderFull().
    // (On a 15 kHz screen of 240 lines the GUI is drawn on 480 lines and squeezed to the framebuffer's 240: canvas() is then that smaller picture.)
    ui::Canvas &canvas() { return half_ && out_ ? *out_ : *canvas_; }
    bool hasCanvas() const { return canvas_ != nullptr; }
    ui::Theme &theme() { return *theme_; }
    ui::Font &regularFont() { return *regular_; }
    ui::Font &boldFont() { return *bold_; }
    // App reports how long presenting the frame took (for the preview timing log).
    void notePresent(double milliseconds);
    void handle(Action action) override;
    std::string hints() const override { return std::string(); }
    // The hold machinery of App (X 2 s, B 2 s) works on these: the focused game's key of the active tab.
    std::string favoritePath() const override { return splash_ ? std::string() : patsgui::favoriteKey(state_); }
    std::string removablePath() const override { return splash_ ? std::string() : patsgui::removeKey(state_); }
    bool incremental() const override { return true; }
    // The new GUI decides what Start means (Done on a keyboard, the search, else the same as A: patsgui::handle), so
    // App must not turn it into Confirm first.
    bool usesStartAction() const override { return true; }
    bool wantsText() const override { return !splash_ && patsgui::wantsText(state_); }

private:
    void ensureResources(int width, int height);
    void refreshSystemValues();
    void logPreviewStats();
    void logInputStats(bool force);
    // Draws the whole screen description into the display list and paints the changed tiles on canvas_; returns the
    // repainted rectangles (all of the screen when `everything`).
    const std::vector<ui::Rect> &paintFrame(bool everything);
    // Applies the Classic settings that decide the look (text and hint size, high contrast and its color, color
    // theme, dark mode, font files) to the framework theme and fonts when they differ from what was applied.
    // Cheap (a few ints and two strings compared); redraws only on a change.
    void syncLook();

    Context &context_;
    std::function<void()> onClose_;

    std::unique_ptr<ui::Font> regular_;
    std::unique_ptr<ui::Font> bold_;
    std::unique_ptr<ui::Canvas> canvas_;         // what the GUI draws on; twice the framebuffer's lines when half_
    std::unique_ptr<ui::Canvas> out_;            // half_: the framebuffer-sized picture made from canvas_
    bool half_ = false;                          // the framebuffer has 300 lines or less (a 15 kHz screen): draw on twice the lines, squeeze
    std::vector<uint32_t> halfBuf_;
    ui::Rect halve(const ui::Rect &logical);     // squeezes the lines of a region of canvas_ into out_; returns the region of out_
    Presentation renderLogical(int width, int height, bool fullRedraw, std::vector<ui::Rect> &regions);
    std::unique_ptr<ui::RetainedFrame> frame_;   // the display list and tile hashes of what canvas_ shows
    std::unique_ptr<ui::Theme> theme_;
    bool databaseSaid_ = false;           // the toast that the database cannot be opened was shown
    bool sampleHinted_ = false;           // the toast that a game list built under the sample data shows after a restart was shown
    uint64_t noticeSerial_ = 0;           // Context::messageSerial already shown as a toast
    patsgui::LookSettings appliedLook_;   // what theme_ and the fonts show now
    patsgui::Assets assets_;

    // The real library when the Classic library has systems, otherwise the sample data.
    std::unique_ptr<patsgui::Library> library_;
    std::unique_ptr<patsgui::Services> services_;
    // The Settings tab's services: one adapter per category on the Classic objects (src/host/bridge/settings/).
    std::unique_ptr<SettingsAdapters> settingsAdapters_;
    uint64_t drawnRevision_ = 0;
    patsgui::State state_;
    patsgui::SystemValues values_;
    float splashSeconds_ = 0.0f;
    bool splash_ = true;
    // The network and the drives are looked at on their own timers, as Classic's TopBar does (10 s and 30 s), not only when the minute changes:
    // after boot the network comes up long after the GUI, and the screen must follow within seconds. While offline it looks every 3 s.
    float networkTimer_ = 0.0f, diskTimer_ = 0.0f;
    int online_ = -1;             // the link at the last look: -1 not looked yet, 0 offline, 1 connected
    float usageTimer_ = 0.0f;     // developer mode: CPU and RAM every 2 s
    ResourceUsage usage_;
    int lastMinute_ = -1;
    std::string refreshSeen_;      // the last value of the API's refresh signal
    GameMatchJob matchJob_;       // "which game is this" over the API
    GameRefreshJob refreshJob_;   // "refresh one game" over the API
    std::string curationSeq_;      // the last change to the database's games that the lists show
    std::map<std::string, std::vector<std::string>> skippedFolders_;   // the folders the lists leave out
    void answerApiCalls();
    bool apiJobsWatch_ = false;   // a library job was started through the API: the service is stepped until it ends
    float inboxSeconds_ = 0.0f;   // since the API's launch inbox was looked at
    std::string mainStamp_;   // build stamp of the installed Main ("-": none found)
    bool lastUse24_ = true;       // the clock was last built with this Time format and time zone
    std::string lastZone_;
    std::atomic<bool> dirty_{true};   // also set from worker threads (a picture or an answer arrived: AdapterEnv::invalidate)
    bool firstRunSeen_ = false;   // the first-start guide was open: when it ends the screen reopens on the library it built

    // Video preview: a new frame (Library::previewFrameSerial) without any other change repaints only the
    // video picture. The numbers go to the debug log about every 5 s while a video plays.
    uint64_t drawnSerial_ = 0;
    bool previewDirty_ = false;
    struct PreviewStats {
        double start = 0;                  // seconds, steady clock; 0 = no window open
        int partial = 0, full = 0, presents = 0;
        double partialMs = 0, fullMs = 0, presentMs = 0;
    } stats_;

    // Input latency and frame cost, one debug-log line per ~5 s window while keys are pressed (never per frame).
    struct InputStats {
        double start = 0;                       // the window opened at the first key; 0 = none open
        int keys = 0, frames = 0, fullFrames = 0, presents = 0;
        double recordMs = 0, recordMax = 0;     // building the display list: shell + tab + overlays
        double paintMs = 0, paintMax = 0;       // rasterising the changed tiles
        double copyMs = 0, copyMax = 0;         // copying them onto App's canvas
        double presentMs = 0, presentMax = 0;   // App's present to the framebuffer
        double dirtyPixels = 0;
        int latencies = 0;
        double latencySum = 0, latencyMax = 0;  // key handled -> frame with it presented
    } input_;
    std::vector<double> keyStamps_;             // handled keys whose frame has not been drawn yet
    std::vector<double> inFlight_;              // drawn, waiting for App's present
};
