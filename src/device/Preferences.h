#pragma once

#include "GameFolders.h"
#include <string>
#include <vector>
#include <vector>

#include "Paths.h"

enum class TabDisplay { Names, Icons, Both };

// A handful of on/off toggles for parts of the interface someone might not want to see.
// One flat file, one line per value that differs from its default, so a fresh install
// needs no file at all and adding a future toggle needs no migration.
namespace sources { struct Item; enum class Kind; }

class Preferences {
public:
    bool load(const std::string &file = kDefaultFile);

    bool showGamesTab() const { return showGamesTab_; }
    void setShowGamesTab(bool show);

    // The Arcade tab. On by default, but only ever shown when the library actually holds
    // Arcade games — see App — so this is the switch for someone who has them and does not
    // want the tab.
    bool showArcadeTab() const { return showArcadeTab_; }
    void setShowArcadeTab(bool show);
    // The Favorites and Playlists tabs (Settings -> Interface -> Tabs). The Playlists tab is also only there while a playlist exists.
    bool showFavoritesTab() const { return showFavoritesTab_; }
    void setShowFavoritesTab(bool show);
    bool showPlaylistsTab() const { return showPlaylistsTab_; }
    void setShowPlaylistsTab(bool show);

    bool showArcadeInConsoles() const { return showArcadeInConsoles_; }
    void setShowArcadeInConsoles(bool show);
    // Settings -> Library -> Game folders (GameFolders.h).
    const gamefolders::Config &gameFolders() const { return gameFolders_; }
    void setGameFolders(const gamefolders::Config &config);

    bool organizeGameVersions() const { return organizeGameVersions_; }
    void setOrganizeGameVersions(bool enabled);

    // The tab shown at startup: "home" (default), "favorites", "systems" (Consoles), "games"
    // or "arcade". A tab that is hidden at startup falls back to Home.
    const std::string &startTab() const { return startTab_; }
    void setStartTab(const std::string &tab);

    TabDisplay tabDisplay() const { return tabDisplay_; }
    void setTabDisplay(TabDisplay display);

    bool showBoxArt() const { return showBoxArt_; }
    // The description of a game in its options (from TheGamesDB or ScreenScraper.fr). Off: the options keep their calm layout.
    bool showDescriptions() const { return showDescriptions_; }
    // The screenshot strip of the game options. Off: the room goes to the rest (the CRT displays have little of it).
    bool showScreenshots() const { return showScreenshots_; }
    // Settings -> System: the database's backups also go to every USB drive. On by default.
    bool backupToUsb() const { return backupToUsb_; }
    void setBackupToUsb(bool on);
    void setShowScreenshots(bool show);
    // A Commodore 64 disk is typed in after the start: LOAD"*",8,1 and RUN, so a game starts without a keyboard. Off by default.
    bool autoStartDisks() const { return autoStartDisks_; }
    void setAutoStartDisks(bool on);
    void setShowDescriptions(bool show);
    void setShowBoxArt(bool show);

    bool loadSmallBoxartsInGridView() const { return loadSmallBoxartsInGridView_; }
    void setLoadSmallBoxartsInGridView(bool enabled);

    bool startSoundEnabled() const { return startSoundEnabled_; }
    void setStartSoundEnabled(bool enabled);

    // Menu sounds (navigation tick, tab change, game launch) are switched off for 0.9.0: owner decision 2026-11-24, the tick came
    // much too late. The setting, the saved value and the code stay for a later release; Start sound is separate and unchanged.
    bool menuSoundsEnabled() const { return false; }
    void setMenuSoundsEnabled(bool enabled);

    bool useSpaceGrotesk() const { return useSpaceGrotesk_; }
    void setUseSpaceGrotesk(bool use);

    int fontSizeScale() const { return fontSizeScale_; }
    // Size of the controller hints at the bottom left: 100, 115 or 130 percent.
    int hintSizeScale() const { return hintSizeScale_; }
    void setHintSizeScale(int scale);
    void setFontSizeScale(int scale);

    bool highContrast() const { return highContrast_; }
    // Index into Theme's high-contrast colors (see ThemeNames::highContrastColorName). Only used while High contrast is on.
    int highContrastColor() const { return highContrastColor_; }
    void setHighContrastColor(int index);
    void setHighContrast(bool enabled);

    int colorTheme() const { return colorTheme_; }
    void setColorTheme(int index);
    bool darkMode() const { return darkMode_; }
    void setDarkMode(bool enabled);
    // TheGamesDB as a source of the box art run (Settings -> Game data -> TheGamesDB). Off by default: each game it is asked about costs two
    // API calls of a small monthly allowance.
    // Settings -> Cores -> Skip verification: every Arcade .mra is listed, unchecked. Off by default.
    bool skipArcadeVerification() const { return skipArcadeVerification_; }
    void setSkipArcadeVerification(bool skip);
    // Settings -> Cores, Arcade: what "Core and MRA updates" covers besides the official files. All off by default.
    bool loadAlternativeMras() const { return loadAlternativeMras_; }
    bool loadJtCores() const { return loadJtCores_; }
    bool loadJtMras() const { return loadJtMras_; }
    void setCoreSources(bool alternatives, bool jtCores, bool jtMras);
    bool theGamesDbBoxart() const { return theGamesDbBoxart_; }
    void setTheGamesDbBoxart(bool enabled);

    // ScreenScraper.fr video previews (Settings -> ScreenScraper.fr). Off by default.
    bool screenScraperEnabled() const { return screenScraperEnabled_; }
    void setScreenScraperEnabled(bool enabled);
    // Video of the selected game. It needs ScreenScraper on; switching it off leaves covers, screenshots and information.
    bool videoPreviews() const { return videoPreviews_; }
    void setVideoPreviews(bool on);
    // Volume of the video previews' sound in percent: 0 (off, the default), 100, 75, 50, 25 or 10.
    int screenScraperVolume() const { return screenScraperVolume_; }
    void setScreenScraperVolume(int percent);
    int screenScraperDelay() const { return screenScraperDelay_; }          // seconds, 5..30 step 5
    void setScreenScraperDelay(int seconds);
    // The order of the sources of one kind of data (SourceOrder.h), kept in the database. An empty list restores the default.
    void setSourceOrder(sources::Kind kind, const std::vector<sources::Item> &items);

    // The order of the regions (RegionOrder.h): "us,eu,jp" and the other five. The ScreenScraper region is its first one.
    const std::string &regionOrder() const { return regionOrder_; }
    void setRegionOrder(const std::string &order);
    const std::string &language() const { return language_; }   // of descriptions: en, de, fr, es, it, pt
    void setLanguage(const std::string &language);
    bool artRegionFromFile() const { return artRegionFromFile_; }   // pictures follow the game file instead of the order
    void setArtRegionFromFile(bool on);
    std::string screenScraperRegion() const { return regionOrder_.substr(0, 2); }   // eu, us, jp
    void setScreenScraperRegion(const std::string &region);
    int screenScraperStorageLimitMb() const { return screenScraperStorageMb_; }  // 0 = unlimited
    void setScreenScraperStorageLimitMb(int megabytes);

    int screensaverDelay() const { return screensaverDelay_; }
    void setScreensaverDelay(int seconds);
    const std::string &screensaverStyle() const { return screensaverStyle_; }
    void setScreensaverStyle(const std::string &style);
    // The attract mode (screensaver style "attract", docs: _vnext/ATTRACT-MODE.md): where its games come from ("all", "favorites", "recent" or
    // "system:<NAME>") and how long each one runs (3, 5, 10 or 20 minutes).
    const std::string &attractSource() const { return attractSource_; }
    void setAttractSource(const std::string &source);
    int attractGameMinutes() const { return attractGameMinutes_; }
    void setAttractGameMinutes(int minutes);

    // A shared game view (grid/list/small) or "individual" for per-tab views.
    const std::string &defaultView() const { return defaultView_; }
    void setDefaultView(const std::string &view);
    const std::string &homeView() const { return homeView_; }
    const std::string &favoritesView() const { return favoritesView_; }
    const std::string &consolesView() const { return consolesView_; }
    const std::string &gamesView() const { return gamesView_; }
    void setHomeView(const std::string &view);
    void setFavoritesView(const std::string &view);
    void setConsolesView(const std::string &view);
    void setGamesView(const std::string &view);

    const std::string &faceButtonStyle() const { return faceButtonStyle_; }
    void setFaceButtonStyle(const std::string &style);

    // The right face button confirms and the bottom one goes back (default: the bottom button confirms). Only the GUI's own
    // navigation and its hints follow; the MiSTer's controller mappings are not touched.
    bool confirmOnRight() const { return confirmOnRight_; }
    void setConfirmOnRight(bool right);

    // Off by default — the only network access in this project that is not something the
    // user just asked for in the moment (the box art scraper is a button; this would run on
    // its own), so it opts in rather than out. See UpdateService.
    bool checkForUpdates() const { return checkForUpdates_; }
    void setCheckForUpdates(bool check);

    // 0.9.1: start games with the RetroAchievements cores (Settings -> RetroAchievements). Off by default; the account
    // and the cores are separate (RetroAchievementsService), this only says what the GUI starts.
    bool retroAchievementsEnabled() const { return retroAchievementsEnabled_; }
    void setRetroAchievementsEnabled(bool enabled);

    // Written once when the first-use onboarding is completed or skipped.
    bool onboardingComplete() const { return onboardingComplete_; }
    bool onboardingStarted() const { return onboardingStarted_; }
    void setOnboardingStarted(bool started);
    void setOnboardingComplete(bool complete);

    bool use24HourClock() const { return use24HourClock_; }
    void setUse24HourClock(bool value);

    const std::string &timeZone() const { return timeZone_; }
    bool setTimeZone(const std::string &zone);
    static std::vector<std::string> timeZoneRegions();
    static std::vector<std::string> timeZonesIn(const std::string &region);
    void applyTimeZone() const;

    static constexpr const char *kDefaultFile = MISTER_PAT_ROOT "/preferences.txt";

private:
    bool save() const;

    bool showGamesTab_ = true;
    bool showArcadeTab_ = true;
    bool showFavoritesTab_ = true;
    bool showPlaylistsTab_ = true;
    bool showArcadeInConsoles_ = false;
    bool organizeGameVersions_ = true;
    gamefolders::Config gameFolders_;
    TabDisplay tabDisplay_ = TabDisplay::Names;
    std::string startTab_ = "home";
    bool showBoxArt_ = true;
    bool showDescriptions_ = false;
    bool showScreenshots_ = true;
    bool backupToUsb_ = true;
    bool autoStartDisks_ = false;
    bool loadSmallBoxartsInGridView_ = false;
    bool startSoundEnabled_ = true;
    bool menuSoundsEnabled_ = true;
    bool useSpaceGrotesk_ = true;
    int fontSizeScale_ = 100;
    int hintSizeScale_ = 100;
    bool highContrast_ = false;
    int highContrastColor_ = 2; // ThemeNames::kDefaultHighContrastColor (Yellow)
    int colorTheme_ = 0;
    bool darkMode_ = true;
    bool theGamesDbBoxart_ = false;
    bool loadAlternativeMras_ = false, loadJtCores_ = false, loadJtMras_ = false;
    bool skipArcadeVerification_ = false;
    bool screenScraperEnabled_ = false;
    bool videoPreviews_ = true;
    int screenScraperVolume_ = 0;
    int screenScraperDelay_ = 5;
    std::string regionOrder_ = "us,eu,jp", language_ = "en";
    bool artRegionFromFile_ = false;
    void applyRegions() const;
    int screenScraperStorageMb_ = 256;
    int screensaverDelay_ = 0;
    std::string screensaverStyle_ = "dimmed";
    std::string attractSource_ = "all";
    int attractGameMinutes_ = 5;
    std::string defaultView_ = "grid";
    std::string homeView_ = "grid";
    std::string favoritesView_ = "grid";
    std::string consolesView_ = "grid";
    std::string gamesView_ = "grid";
    std::string faceButtonStyle_ = "xbox";
    bool confirmOnRight_ = false;
    bool checkForUpdates_ = true;   // on by default (owner decision, 2026-11-23)
    bool retroAchievementsEnabled_ = false;
    bool onboardingComplete_ = false;
    bool onboardingStarted_ = false;
    bool use24HourClock_ = true;
    std::string timeZone_; // empty follows MiSTer's system time zone
    std::string file_ = kDefaultFile;
};
