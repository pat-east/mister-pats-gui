#include "Preferences.h"
#include "RegionOrder.h"
#include "SourceOrder.h"
#include "ThemeNames.h"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <sys/stat.h>

#include <time.h>

#include "SafeFileWrite.h"
#include "SettingsText.h"
#include "Storage.h"

namespace {

// The stored attract sources: "all", "favorites", "recent", "system:<NAME>" and "playlist:<id>" (8 lowercase hex characters).
bool validAttractSource(const std::string &source) {
    if (source == "all" || source == "favorites" || source == "recent") return true;
    if (source.find('\n') != std::string::npos) return false;
    if (source.compare(0, 7, "system:") == 0) return source.size() > 7;
    if (source.compare(0, 9, "playlist:") == 0) {
        if (source.size() != 17) return false;
        for (size_t i = 9; i < 17; ++i)
            if (!((source[i] >= '0' && source[i] <= '9') || (source[i] >= 'a' && source[i] <= 'f'))) return false;
        return true;
    }
    return false;
}

bool validGameView(const std::string &view) {
    return view == "grid" || view == "list" || view == "small" || view == "sliding";
}

constexpr const char *kZoneInfo = "/usr/share/zoneinfo/posix";
constexpr const char *kLinuxTimezone = "/media/fat/linux/timezone";

void listDirectories(const std::string &path, std::vector<std::string> &out) {
    DIR *dir = opendir(path.c_str());
    if (!dir) return;
    while (dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        struct stat info{};
        const std::string child = path + "/" + name;
        if (lstat(child.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) out.push_back(name);
    }
    closedir(dir);
}

void listZoneFiles(const std::string &root, const std::string &relative,
                   std::vector<std::string> &out) {
    const std::string path = relative.empty() ? root : root + "/" + relative;
    DIR *dir = opendir(path.c_str());
    if (!dir) return;
    while (dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        const std::string childRelative = relative.empty() ? name : relative + "/" + name;
        const std::string child = root + "/" + childRelative;
        struct stat linkInfo{};
        if (lstat(child.c_str(), &linkInfo) != 0) continue;
        if (S_ISDIR(linkInfo.st_mode)) {
            listZoneFiles(root, childRelative, out);
            continue;
        }
        struct stat targetInfo{};
        if (stat(child.c_str(), &targetInfo) == 0 && S_ISREG(targetInfo.st_mode))
            out.push_back(childRelative);
    }
    closedir(dir);
}

} // namespace

std::vector<std::string> Preferences::timeZoneRegions() {
    std::vector<std::string> regions;
    listDirectories(kZoneInfo, regions);
    std::sort(regions.begin(), regions.end());
    return regions;
}

std::vector<std::string> Preferences::timeZonesIn(const std::string &region) {
    if (region.empty() || region.find('/') != std::string::npos || region == "." ||
        region == "..") return {};
    const std::string root = std::string(kZoneInfo) + "/" + region;
    std::vector<std::string> zones;
    listZoneFiles(root, "", zones);
    std::sort(zones.begin(), zones.end());
    return zones;
}

bool Preferences::load(const std::string &file) {
    file_ = file;
    showGamesTab_ = true;
    showArcadeTab_ = true;
    showFavoritesTab_ = true;
    showPlaylistsTab_ = true;
    showArcadeInConsoles_ = false;
    organizeGameVersions_ = true;
    gameFolders_ = gamefolders::Config();
    coversOnCard_ = false;
    tabDisplay_ = TabDisplay::Names;
    startTab_ = "home";
    showBoxArt_ = true;
    showDescriptions_ = false;
    showScreenshots_ = true;
    backupToUsb_ = true;
    autoStartDisks_ = false;
    loadSmallBoxartsInGridView_ = false;
    startSoundEnabled_ = true;
    menuSoundsEnabled_ = true;
    useSpaceGrotesk_ = true;
    fontSizeScale_ = 100;
    hintSizeScale_ = 100;
    highContrast_ = false;
    highContrastColor_ = ThemeNames::kDefaultHighContrastColor;
    colorTheme_ = ThemeNames::kDefaultColorTheme;
    darkMode_ = true;
    theGamesDbBoxart_ = false;
    loadAlternativeMras_ = loadJtCores_ = loadJtMras_ = false;
    skipArcadeVerification_ = false;
    screenScraperEnabled_ = false;
    screenScraperVolume_ = 0;
    screenScraperDelay_ = 5;
    regionOrder_ = "us,eu,jp";
    language_ = "en";
    artRegionFromFile_ = false;
    screenScraperStorageMb_ = 256;
    screensaverDelay_ = 0;
    screensaverStyle_ = "dimmed";
    attractSource_ = "all";
    attractGameMinutes_ = 5;
    defaultView_ = "grid";
    homeView_ = favoritesView_ = consolesView_ = gamesView_ = "grid";
    faceButtonStyle_ = "xbox";
    confirmOnRight_ = false;
    checkForUpdates_ = true;
    retroAchievementsEnabled_ = false;
    onboardingComplete_ = false;
    onboardingStarted_ = false;
    use24HourClock_ = true;
    timeZone_.clear();

    // The same lines from either side: the file, or the database's "ui." options.
    std::stringstream in;
    bool found = false;
    std::map<std::string, std::string> options;
    db::Database *database = storage::settings(file_, kDefaultFile);
    if (database && db::values(*database, db::Store::Options, settingstext::kPreferences, options)) {
        found = !options.empty();
        in << settingstext::preferenceText(options);
    } else {
        std::ifstream file(file_);
        found = bool(file);
        if (found) in << file.rdbuf();
    }
    sources::reset();
    if (database)
        for (const auto &kind : db::sourceOrders(*database)) {
            sources::Kind which;
            if (!sources::kindOf(kind.first, which)) continue;
            std::vector<sources::Item> items;
            for (const db::SourceRow &row : kind.second) items.push_back({row.source, row.on});
            sources::set(which, items);
        }
    if (!found) {
        applyRegions();
        gamefolders::set(gameFolders_);
        gamefolders::setCoversOnCard(coversOnCard_);
        applyTimeZone();
        return false;
    }

    std::string line;
    bool hasHomeView = false;
    bool hasFavoritesView = false;
    bool hasConsolesView = false;
    bool hasGamesView = false;
    bool hasCheckForUpdates = false;
    while (std::getline(in, line)) {
        // Trim a trailing carriage return, in case the file was ever touched from Windows.
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line == "showGamesTab=0") showGamesTab_ = false;
        else if (line == "showArcadeTab=0") showArcadeTab_ = false;
        else if (line == "coversOnCard=1") coversOnCard_ = true;
        else if (line == "gameFoldersMerge=1") gameFolders_.merge = true;
        else if (line.compare(0, 15, "gameFoldersOff=") == 0) gameFolders_.off = gamefolders::split(line.substr(15));
        else if (line.compare(0, 12, "gameFolders=") == 0) gameFolders_.custom = gamefolders::split(line.substr(12));
        else if (line == "showFavoritesTab=0") showFavoritesTab_ = false;
        else if (line == "showPlaylistsTab=0") showPlaylistsTab_ = false;
        else if (line == "showArcadeInConsoles=1") showArcadeInConsoles_ = true;
        else if (line == "organizeGameVersions=0") organizeGameVersions_ = false;
        else if (line == "startTab=favorites" || line == "startTab=systems" ||
                 line == "startTab=games" || line == "startTab=arcade" || line == "startTab=playlists")
            startTab_ = line.substr(9);
        else if (line == "tabDisplay=icons") tabDisplay_ = TabDisplay::Icons;
        else if (line == "tabDisplay=both") tabDisplay_ = TabDisplay::Both;
        else if (line == "showBoxArt=0") showBoxArt_ = false;
        else if (line == "showDescriptions=1") showDescriptions_ = true;
        else if (line == "showScreenshots=0") showScreenshots_ = false;
        else if (line == "backupToUsb=0") backupToUsb_ = false;
        else if (line == "autoStartDisks=1") autoStartDisks_ = true;
        else if (line == "loadSmallBoxartsInGridView=1") loadSmallBoxartsInGridView_ = true;
        else if (line == "startSound=0") startSoundEnabled_ = false;
        else if (line == "menuSounds=0") menuSoundsEnabled_ = false;
        else if (line == "useSpaceGrotesk=0") useSpaceGrotesk_ = false;
        else if (line == "fontSizeScale=115") fontSizeScale_ = 115;
        else if (line == "fontSizeScale=130") fontSizeScale_ = 130;
        else if (line == "hintSizeScale=115") hintSizeScale_ = 115;
        else if (line == "hintSizeScale=130") hintSizeScale_ = 130;
        else if (line == "highContrast=1") highContrast_ = true;
        else if (line.compare(0, 18, "highContrastColor=") == 0) {
            // Stored by name, so reordering the colors never changes anyone's choice.
            for (int i = 0; i < ThemeNames::kHighContrastColors; ++i)
                if (line.substr(18) == ThemeNames::highContrastColorName(i)) highContrastColor_ = i;
        }
        else if (line.compare(0, 11, "colorTheme=") == 0) {
            const std::string name = line.substr(11);
            if (name == "MiSTer Blue") colorTheme_ = ThemeNames::kDefaultColorTheme;
            else {
                for (int i = 0; i < ThemeNames::colorThemeCount(); ++i)
                    if (name == ThemeNames::colorThemeName(i)) colorTheme_ = i;
            }
        }
        else if (line == "darkMode=0") darkMode_ = false;
        else if (line.compare(0, 17, "screensaverDelay=") == 0) {
            const int value = std::atoi(line.c_str() + 17);
            if (value == 0 || value == 30 || value == 300 || value == 600 ||
                value == 1200 || value == 1800 || value == 3600)
                screensaverDelay_ = value;
        }
        else if (line == "loadAlternativeMras=1") loadAlternativeMras_ = true;
        else if (line == "loadJtCores=1") loadJtCores_ = true;
        else if (line == "loadJtMras=1") loadJtMras_ = true;
        else if (line == "theGamesDbBoxart=1") theGamesDbBoxart_ = true;
        else if (line == "skipArcadeVerification=1") skipArcadeVerification_ = true;
        else if (line == "screenScraper=1") screenScraperEnabled_ = true;
        else if (line == "screenScraperSound=1") screenScraperVolume_ = 25;   // the first version's switch
        else if (line.compare(0, 20, "screenScraperVolume=") == 0) {
            const int value = std::atoi(line.c_str() + 20);
            if (value == 0 || value == 100 || value == 75 || value == 50 || value == 25 || value == 10)
                screenScraperVolume_ = value;
        }
        else if (line.compare(0, 19, "screenScraperDelay=") == 0) {
            const int value = std::atoi(line.c_str() + 19);
            if (value >= 5 && value <= 30 && value % 5 == 0) screenScraperDelay_ = value;
        }
        // Before 0.10.20 only the ScreenScraper region was chosen: it becomes the first of the order.
        else if (line == "screenScraperRegion=us") regionOrder_ = "us,eu,jp";
        else if (line == "screenScraperRegion=jp") regionOrder_ = "jp,us,eu";
        else if (line.compare(0, 12, "regionOrder=") == 0) {
            for (int i = 0; i < regions::kOrderCount; ++i)
                if (line.compare(12, std::string::npos, regions::orderCode(i)) == 0) regionOrder_ = regions::orderCode(i);
        }
        else if (line.compare(0, 9, "language=") == 0) {
            for (int i = 0; i < regions::kLanguageCount; ++i)
                if (line.compare(9, std::string::npos, regions::languageCode(i)) == 0) language_ = regions::languageCode(i);
        }
        else if (line == "artRegionFromFile=1") artRegionFromFile_ = true;
        else if (line.compare(0, 23, "screenScraperStorageMb=") == 0) {
            const int value = std::atoi(line.c_str() + 23);
            if (value == 0 || value == 256 || value == 512 || value == 1024 || value == 2048 ||
                value == 4096 || value == 8192) screenScraperStorageMb_ = value;
        }
        else if (line == "screensaverStyle=boxart") screensaverStyle_ = "boxart";
        else if (line == "screensaverStyle=boxart-collage") screensaverStyle_ = "boxart-collage";
        else if (line == "screensaverStyle=dimmed") screensaverStyle_ = "dimmed";
        else if (line == "screensaverStyle=attract") screensaverStyle_ = "attract";
        else if (line.compare(0, 14, "attractSource=") == 0) {
            const std::string value = line.substr(14);
            if (validAttractSource(value)) attractSource_ = value;
        }
        else if (line.compare(0, 19, "attractGameMinutes=") == 0) {
            const int value = std::atoi(line.c_str() + 19);
            if (value == 3 || value == 5 || value == 10 || value == 20) attractGameMinutes_ = value;
        }
        else if (line == "checkForUpdates=1") { checkForUpdates_ = true; hasCheckForUpdates = true; }
        else if (line == "checkForUpdates=0") { checkForUpdates_ = false; hasCheckForUpdates = true; }
        else if (line == "retroAchievements=1") retroAchievementsEnabled_ = true;
        else if (line == "onboardingComplete=1") onboardingComplete_ = true;
        else if (line == "onboardingStarted=1") onboardingStarted_ = true;
        else if (line == "use24HourClock=0") use24HourClock_ = false;
        else if (line.compare(0, 9, "timeZone=") == 0) {
            const std::string zone = line.substr(9);
            const size_t slash = zone.find('/');
            if (slash != std::string::npos) {
                const std::string region = zone.substr(0, slash);
                const std::string city = zone.substr(slash + 1);
                for (const std::string &known : timeZonesIn(region))
                    if (known == city) timeZone_ = zone;
            }
        }
        else if (line.compare(0, 12, "defaultView=") == 0) {
            const std::string view = line.substr(12);
            if (validGameView(view) || view == "individual") defaultView_ = view;
        }
        else if (line.compare(0, 9, "homeView=") == 0 && validGameView(line.substr(9))) {
            homeView_ = line.substr(9); hasHomeView = true;
        }
        else if (line.compare(0, 14, "favoritesView=") == 0 && validGameView(line.substr(14))) {
            favoritesView_ = line.substr(14); hasFavoritesView = true;
        }
        else if (line.compare(0, 13, "consolesView=") == 0 && validGameView(line.substr(13))) {
            consolesView_ = line.substr(13); hasConsolesView = true;
        }
        else if (line.compare(0, 10, "gamesView=") == 0 && validGameView(line.substr(10))) {
            gamesView_ = line.substr(10); hasGamesView = true;
        }
        else if (line.compare(0, 14, "confirmButton=") == 0) {
            confirmOnRight_ = line.substr(14) == "right";
        }
        else if (line.compare(0, 16, "faceButtonStyle=") == 0) {
            const std::string style = line.substr(16);
            if (style == "playstation" || style == "nintendo" || style == "xbox")
                faceButtonStyle_ = style;
        }
    }

    if (defaultView_ != "individual") {
        if (!hasHomeView) homeView_ = defaultView_;
        if (!hasFavoritesView) favoritesView_ = defaultView_;
        if (!hasConsolesView) consolesView_ = defaultView_;
        if (!hasGamesView) gamesView_ = defaultView_;
    }

    // Automatic checks are on by default for a new installation. An existing settings file written before
    // that (it has no such line; older versions wrote the line only when the check was on) keeps what it
    // meant: off. Nobody who did not choose it gets a network call they never agreed to.
    if (!hasCheckForUpdates) checkForUpdates_ = false;

    applyTimeZone();
    gamefolders::set(gameFolders_);
    gamefolders::setCoversOnCard(coversOnCard_);
    applyRegions();
    return true;
}

void Preferences::setShowGamesTab(bool show) {
    showGamesTab_ = show;
    save();
}

void Preferences::setShowFavoritesTab(bool show) {
    showFavoritesTab_ = show;
    save();
}

void Preferences::setShowPlaylistsTab(bool show) {
    showPlaylistsTab_ = show;
    save();
}

void Preferences::setShowArcadeTab(bool show) {
    showArcadeTab_ = show;
    save();
}

void Preferences::setShowArcadeInConsoles(bool show) {
    showArcadeInConsoles_ = show;
    save();
}

void Preferences::setGameFolders(const gamefolders::Config &config) {
    gameFolders_ = config;
    gamefolders::set(config);
    save();
}

void Preferences::setCoversOnCard(bool on) {
    coversOnCard_ = on;
    gamefolders::setCoversOnCard(on);
    save();
}

void Preferences::setOrganizeGameVersions(bool enabled) {
    organizeGameVersions_ = enabled;
    save();
}

void Preferences::setStartTab(const std::string &tab) {
    startTab_ = tab;
    save();
}

void Preferences::setTabDisplay(TabDisplay display) {
    tabDisplay_ = display;
    save();
}

void Preferences::setShowBoxArt(bool show) {
    showBoxArt_ = show;
    save();
}

void Preferences::setAutoStartDisks(bool on) {
    autoStartDisks_ = on;
    save();
}

void Preferences::setShowScreenshots(bool show) {
    showScreenshots_ = show;
    save();
}

void Preferences::setBackupToUsb(bool on) {
    backupToUsb_ = on;
    save();
}

void Preferences::setShowDescriptions(bool show) {
    showDescriptions_ = show;
    save();
}

void Preferences::setLoadSmallBoxartsInGridView(bool enabled) {
    loadSmallBoxartsInGridView_ = enabled;
    save();
}

void Preferences::setStartSoundEnabled(bool enabled) {
    startSoundEnabled_ = enabled;
    save();
}

void Preferences::setMenuSoundsEnabled(bool enabled) {
    menuSoundsEnabled_ = enabled;
    save();
}

void Preferences::setUseSpaceGrotesk(bool use) {
    useSpaceGrotesk_ = use;
    save();
}

void Preferences::setFontSizeScale(int scale) {
    if (scale != 100 && scale != 115 && scale != 130) return;
    fontSizeScale_ = scale;
    save();
}

void Preferences::setHighContrastColor(int index) {
    if (index < 0 || index >= ThemeNames::kHighContrastColors) return;
    highContrastColor_ = index;
    save();
}

void Preferences::setHintSizeScale(int scale) {
    if (scale != 100 && scale != 115 && scale != 130) return;
    hintSizeScale_ = scale;
    save();
}

void Preferences::setHighContrast(bool enabled) {
    highContrast_ = enabled;
    save();
}

void Preferences::setColorTheme(int index) {
    if (index < 0 || index >= ThemeNames::colorThemeCount()) return;
    colorTheme_ = index;
    save();
}

void Preferences::setDarkMode(bool enabled) {
    darkMode_ = enabled;
    save();
}

void Preferences::setSkipArcadeVerification(bool skip) {
    skipArcadeVerification_ = skip;
    save();
}

void Preferences::setCoreSources(bool alternatives, bool jtCores, bool jtMras) {
    loadAlternativeMras_ = alternatives;
    loadJtCores_ = jtCores;
    loadJtMras_ = jtMras;
    save();
}

void Preferences::setTheGamesDbBoxart(bool enabled) {
    theGamesDbBoxart_ = enabled;
    save();
}

void Preferences::setScreenScraperEnabled(bool enabled) {
    screenScraperEnabled_ = enabled;
    save();
}

void Preferences::setScreenScraperVolume(int percent) {
    if (percent != 0 && percent != 100 && percent != 75 && percent != 50 && percent != 25 &&
        percent != 10) return;
    screenScraperVolume_ = percent;
    save();
}

void Preferences::setScreenScraperDelay(int seconds) {
    if (seconds < 5 || seconds > 30 || seconds % 5 != 0) return;
    screenScraperDelay_ = seconds;
    save();
}

void Preferences::applyRegions() const {
    regions::setOrder(regionOrder_);
    regions::setLanguage(language_);
    regions::state().artFromFile = artRegionFromFile_;
}

void Preferences::setSourceOrder(sources::Kind kind, const std::vector<sources::Item> &items) {
    sources::set(kind, items);
    db::Database *database = storage::settings(file_, kDefaultFile);
    if (!database) return;
    std::vector<db::SourceRow> rows;
    if (!sources::isDefault(kind))
        for (const sources::Item &item : sources::items(kind)) rows.push_back({item.source, item.on});
    db::writeSourceOrder(*database, sources::code(kind), rows);
}

void Preferences::setRegionOrder(const std::string &order) {
    if (!regions::setOrder(order)) return;
    regionOrder_ = order;
    save();
}

void Preferences::setLanguage(const std::string &language) {
    if (!regions::setLanguage(language)) return;
    language_ = language;
    save();
}

void Preferences::setArtRegionFromFile(bool on) {
    artRegionFromFile_ = on;
    applyRegions();
    save();
}

void Preferences::setScreenScraperRegion(const std::string &region) {
    applyRegions();
    setRegionOrder(regions::withFirst(region));
}

void Preferences::setScreenScraperStorageLimitMb(int megabytes) {
    if (megabytes != 0 && megabytes != 256 && megabytes != 512 && megabytes != 1024 &&
        megabytes != 2048 && megabytes != 4096 && megabytes != 8192) return;
    screenScraperStorageMb_ = megabytes;
    save();
}

void Preferences::setScreensaverDelay(int seconds) {
    if (seconds != 0 && seconds != 30 && seconds != 300 && seconds != 600 &&
        seconds != 1200 && seconds != 1800 && seconds != 3600) return;
    screensaverDelay_ = seconds;
    save();
}

void Preferences::setScreensaverStyle(const std::string &style) {
    if (style != "dimmed" && style != "boxart" && style != "boxart-collage" && style != "attract") return;
    screensaverStyle_ = style;
    save();
}

void Preferences::setAttractSource(const std::string &source) {
    if (!validAttractSource(source)) return;
    attractSource_ = source;
    save();
}

void Preferences::setAttractGameMinutes(int minutes) {
    if (minutes != 3 && minutes != 5 && minutes != 10 && minutes != 20) return;
    attractGameMinutes_ = minutes;
    save();
}

void Preferences::setDefaultView(const std::string &view) {
    if (!validGameView(view) && view != "individual") return;
    defaultView_ = view;
    save();
}

void Preferences::setHomeView(const std::string &view) {
    if (!validGameView(view)) return;
    homeView_ = view;
    save();
}

void Preferences::setFavoritesView(const std::string &view) {
    if (!validGameView(view)) return;
    favoritesView_ = view;
    save();
}

void Preferences::setConsolesView(const std::string &view) {
    if (!validGameView(view)) return;
    consolesView_ = view;
    save();
}

void Preferences::setGamesView(const std::string &view) {
    if (!validGameView(view)) return;
    gamesView_ = view;
    save();
}

void Preferences::setFaceButtonStyle(const std::string &style) {
    if (style != "xbox" && style != "playstation" && style != "nintendo") return;
    faceButtonStyle_ = style;
    save();
}

void Preferences::setConfirmOnRight(bool right) {
    if (confirmOnRight_ == right) return;
    confirmOnRight_ = right;
    save();
}

void Preferences::setCheckForUpdates(bool check) {
    checkForUpdates_ = check;
    save();
}

void Preferences::setRetroAchievementsEnabled(bool enabled) {
    if (retroAchievementsEnabled_ == enabled) return;
    retroAchievementsEnabled_ = enabled;
    save();
}

void Preferences::setOnboardingStarted(bool started) {
    if (onboardingStarted_ == started) return;
    onboardingStarted_ = started;
    save();
}

void Preferences::setOnboardingComplete(bool complete) {
    if (onboardingComplete_ == complete && !onboardingStarted_) return;
    onboardingComplete_ = complete;
    onboardingStarted_ = false;
    save();
}

void Preferences::setUse24HourClock(bool value) {
    use24HourClock_ = value;
    save();
}

bool Preferences::setTimeZone(const std::string &zone) {
    const size_t slash = zone.find('/');
    if (slash == std::string::npos) return false;
    const std::string region = zone.substr(0, slash);
    const std::string city = zone.substr(slash + 1);
    bool valid = false;
    for (const std::string &known : timeZonesIn(region))
        if (known == city) valid = true;
    if (!valid) return false;

    std::ifstream in(std::string(kZoneInfo) + "/" + zone, std::ios::binary);
    if (!in) return false;
    const std::string content((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    if (content.empty() || !SafeFileWrite::atomicWrite(kLinuxTimezone, content)) return false;

    timeZone_ = zone;
    applyTimeZone();
    save();
    return true;
}

void Preferences::applyTimeZone() const {
    if (timeZone_.empty()) unsetenv("TZ");
    else {
        const std::string value = ":/usr/share/zoneinfo/posix/" + timeZone_;
        setenv("TZ", value.c_str(), 1);
    }
    tzset();
}

bool Preferences::save() const {
    std::ostringstream out;

    if (!showGamesTab_) out << "showGamesTab=0\n";
    if (!showArcadeTab_) out << "showArcadeTab=0\n";
    if (coversOnCard_) out << "coversOnCard=1\n";
    if (gameFolders_.merge) out << "gameFoldersMerge=1\n";
    if (!gameFolders_.off.empty()) out << "gameFoldersOff=" << gamefolders::join(gameFolders_.off) << "\n";
    if (!gameFolders_.custom.empty()) out << "gameFolders=" << gamefolders::join(gameFolders_.custom) << "\n";
    if (!showFavoritesTab_) out << "showFavoritesTab=0\n";
    if (!showPlaylistsTab_) out << "showPlaylistsTab=0\n";
    if (showArcadeInConsoles_) out << "showArcadeInConsoles=1\n";
    if (!organizeGameVersions_) out << "organizeGameVersions=0\n";
    if (startTab_ != "home") out << "startTab=" << startTab_ << "\n";
    if (tabDisplay_ == TabDisplay::Icons) out << "tabDisplay=icons\n";
    else if (tabDisplay_ == TabDisplay::Both) out << "tabDisplay=both\n";
    if (!showBoxArt_) out << "showBoxArt=0\n";
    if (showDescriptions_) out << "showDescriptions=1\n";
    if (!showScreenshots_) out << "showScreenshots=0\n";
    if (!backupToUsb_) out << "backupToUsb=0\n";
    if (autoStartDisks_) out << "autoStartDisks=1\n";
    if (loadSmallBoxartsInGridView_) out << "loadSmallBoxartsInGridView=1\n";
    if (!startSoundEnabled_) out << "startSound=0\n";
    if (!menuSoundsEnabled_) out << "menuSounds=0\n";
    if (!useSpaceGrotesk_) out << "useSpaceGrotesk=0\n";
    if (fontSizeScale_ != 100) out << "fontSizeScale=" << fontSizeScale_ << "\n";
    if (hintSizeScale_ != 100) out << "hintSizeScale=" << hintSizeScale_ << "\n";
    if (highContrast_) out << "highContrast=1\n";
    if (highContrastColor_ != ThemeNames::kDefaultHighContrastColor)
        out << "highContrastColor=" << ThemeNames::highContrastColorName(highContrastColor_) << "\n";
    if (colorTheme_ != ThemeNames::kDefaultColorTheme)
        out << "colorTheme=" << ThemeNames::colorThemeName(colorTheme_) << "\n";
    if (!darkMode_) out << "darkMode=0\n";
    if (loadAlternativeMras_) out << "loadAlternativeMras=1\n";
    if (loadJtCores_) out << "loadJtCores=1\n";
    if (loadJtMras_) out << "loadJtMras=1\n";
    if (theGamesDbBoxart_) out << "theGamesDbBoxart=1\n";
    if (skipArcadeVerification_) out << "skipArcadeVerification=1\n";
    if (screenScraperEnabled_) out << "screenScraper=1\n";
    if (screenScraperVolume_ != 0) out << "screenScraperVolume=" << screenScraperVolume_ << "\n";
    if (screenScraperDelay_ != 5) out << "screenScraperDelay=" << screenScraperDelay_ << "\n";
    if (regionOrder_ != "us,eu,jp") out << "regionOrder=" << regionOrder_ << "\n";
    if (language_ != "en") out << "language=" << language_ << "\n";
    if (artRegionFromFile_) out << "artRegionFromFile=1\n";
    if (screenScraperStorageMb_ != 256) out << "screenScraperStorageMb=" << screenScraperStorageMb_ << "\n";
    if (screensaverDelay_ != 0) out << "screensaverDelay=" << screensaverDelay_ << "\n";
    if (screensaverStyle_ != "dimmed") out << "screensaverStyle=" << screensaverStyle_ << "\n";
    if (attractSource_ != "all") out << "attractSource=" << attractSource_ << "\n";
    if (attractGameMinutes_ != 5) out << "attractGameMinutes=" << attractGameMinutes_ << "\n";
    if (defaultView_ != "grid") out << "defaultView=" << defaultView_ << "\n";
    if (homeView_ != "grid") out << "homeView=" << homeView_ << "\n";
    if (favoritesView_ != "grid") out << "favoritesView=" << favoritesView_ << "\n";
    if (consolesView_ != "grid") out << "consolesView=" << consolesView_ << "\n";
    if (gamesView_ != "grid") out << "gamesView=" << gamesView_ << "\n";
    if (faceButtonStyle_ != "xbox") out << "faceButtonStyle=" << faceButtonStyle_ << "\n";
    if (confirmOnRight_) out << "confirmButton=right\n";
    out << "checkForUpdates=" << (checkForUpdates_ ? "1" : "0") << "\n";   // always written: the default differs between new and old files
    if (retroAchievementsEnabled_) out << "retroAchievements=1\n";
    if (onboardingComplete_) out << "onboardingComplete=1\n";
    if (onboardingStarted_) out << "onboardingStarted=1\n";
    if (!use24HourClock_) out << "use24HourClock=0\n";
    if (!timeZone_.empty()) out << "timeZone=" << timeZone_ << "\n";

    if (db::Database *database = storage::settings(file_, kDefaultFile)) {
        std::vector<std::string> lines;
        std::istringstream text(out.str());
        for (std::string line; std::getline(text, line);) lines.push_back(line);
        if (db::replaceValues(*database, db::Store::Options, settingstext::kPreferences, settingstext::preferenceOptions(lines))) return true;
    }
    std::ofstream file(file_, std::ios::trunc);
    if (!(file << out.str())) {
        std::printf("preferences: cannot write %s\n", file_.c_str());
        return false;
    }
    return true;
}
