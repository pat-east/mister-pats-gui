#include "app/settings/GameDataSettings.h"

#include "app/settings/StandardPages.h"
#include "app/settings/library/Values.h"

namespace patsgui {
namespace {

using namespace menu;

PATSGUI_OPTIONS(kVideoSound, {"settings.opt.soundOff", "Off"}, {"settings.opt.v100", "100%"}, {"settings.opt.v75", "75%"},
     {"settings.opt.v50", "50%"}, {"settings.opt.v25", "25%"}, {"settings.opt.v10", "10%"});
PATSGUI_OPTIONS(kLanguage, {"settings.opt.en", "English"}, {"settings.opt.de", "Deutsch"}, {"settings.opt.fr", "Fran\xC3\xA7" "ais"},
     {"settings.opt.es", "Espa\xC3\xB1ol"}, {"settings.opt.it", "Italiano"}, {"settings.opt.pt", "Portugu\xC3\xAAs"});
PATSGUI_OPTIONS(kDelay, {"settings.opt.d5", "5 seconds"}, {"settings.opt.d10", "10 seconds"}, {"settings.opt.d15", "15 seconds"},
     {"settings.opt.d20", "20 seconds"}, {"settings.opt.d25", "25 seconds"}, {"settings.opt.d30", "30 seconds"});
PATSGUI_OPTIONS(kStorage, {"settings.opt.g256", "256 MB"}, {"settings.opt.g512", "512 MB"}, {"settings.opt.g1", "1 GB"},
     {"settings.opt.g2", "2 GB"}, {"settings.opt.g4", "4 GB"}, {"settings.opt.g8", "8 GB"},
     {"settings.opt.unlimited", "Unlimited"});

// What is set up once and then left alone: where the game facts, the pictures and the videos come from, and how versions are grouped. The rows keep their
// "library.*" ids: the behavior (values, activation, polling) is LibrarySettings's, which this category inherits.
const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory gameData{"gamedata", "Game data", Cond::Always, {}};
        gameData.rows = {
            action("library.info", "Game info",
                   "Publisher, genre, year, players and rating from libretro and LaunchBox. No account needed.",
                   "New: facts from libretro and LaunchBox, plus a rating"),
            toggle("library.versions", "Organize game-versions",
                   "Group ROMs with region, revision or language suffixes under one title.", true),
            status("library.region", "Region order",
                   "Your first region: used for system names, titles, pictures and the version offered first.",
                   "Opens the list of orders; the one chosen counts at once"),
            status("library.artregion", "Pictures follow",
                   "Box art of your first region, or of the region the game file is from.",
                   "Opens the two choices with what they mean"),
            cycle("library.language", "Description language",
                  "The language of the descriptions from ScreenScraper.fr, where it has them; else English. It counts for texts fetched from now on.",
                  kLanguage, PATSGUI_COUNT(kLanguage)),
            action("library.sources", "Data sources",
                   "Which source is asked first for titles, pictures, videos, texts, facts and ratings.",
                   "New: the order of the sources"),
            heading("library.tgdb.heading", "TheGamesDB"),
            status("library.tgdb", "Status",
                   "Box art, screenshots and release year from TheGamesDB. Needs an API key. Select to test it.",
                   "Classic: key check, result as toast; value is the check status. Without a key: opens the key entry"),
            status("library.tgdb.key", "API key",
                   "Your free key from thegamesdb.net. Select to enter and test it. Leave it empty to remove it.",
                   "On-screen keyboard entry; a physical keyboard types into it"),
            toggle("library.tgdb.boxart", "Use as boxart source",
                   "Ask TheGamesDB when libretro has no cover. Each game costs two requests of your monthly allowance.",
                   false),
            heading("library.ss.heading", "ScreenScraper.fr"),
            toggle("library.ss.use", "Use ScreenScraper",
                   "Covers, screenshots, videos and game information from ScreenScraper.fr. Needs a free account.",
                   false),
            because(enabledWhen(toggle("library.ss.video", "Video previews",
                                       "Video of the selected game in the List view.", true),
                                Cond::ScreenScraperOn), "Turn on Use ScreenScraper first."),
            status("library.ss.account", "Account",
                   "Shows whether your ScreenScraper login works. Select to check again.",
                   "Classic: checks the login again; value is the account state"),
            status("library.ss.user", "User name", "The user name of your own ScreenScraper account.",
                   "Classic: on-screen keyboard entry"),
            status("library.ss.password", "Password",
                   "Saved as plain text on the card: use a password you use nowhere else.",
                   "Classic: on-screen keyboard entry (masked)"),
            cycle("library.ss.sound", "Video sound",
                  "How loud video previews are. The MiSTer's own volume stays. Applies to the next video.",
                  kVideoSound, PATSGUI_COUNT(kVideoSound)),
            cycle("library.ss.delay", "Preview delay",
                  "How long a game must stay selected before its video is looked up, in steps of 5 seconds up to 30. Nothing is requested while you scroll.",
                  kDelay, PATSGUI_COUNT(kDelay)),
            action("library.ss.videos", "Scraped videos",
                   "See downloaded videos and their space, and delete them.",
                   "New: list of the cached videos with delete"),
            cycle("library.ss.storage", "Video storage limit",
                  "Space for videos on the card. The oldest are deleted first.",
                  kStorage, PATSGUI_COUNT(kStorage)),
        };
        return gameData;
    }();
    return category;
}

void strings(ui::Catalog &c) { registerTable(c, table()); }

}  // namespace

std::vector<VisibleRow> GameDataSettings::rows(const MenuState &state) const { return visibleRows(table(), state); }

PATSGUI_REGISTER_SETTINGS_CATEGORY(GameDataSettings, strings);

}  // namespace patsgui
