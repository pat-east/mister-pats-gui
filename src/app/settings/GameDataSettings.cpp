#include "app/settings/GameDataSettings.h"

#include "app/settings/StandardPages.h"
#include "app/settings/library/Values.h"

namespace patsgui {
namespace {

using namespace menu;

PATSGUI_OPTIONS(kVideoSound, {"settings.opt.soundOff", "Off"}, {"settings.opt.v100", "100%"}, {"settings.opt.v75", "75%"},
     {"settings.opt.v50", "50%"}, {"settings.opt.v25", "25%"}, {"settings.opt.v10", "10%"});
PATSGUI_OPTIONS(kArtRegion, {"settings.opt.artRegion", "Region order"}, {"settings.opt.artFile", "Game file"});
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
                   "Download developer, publisher, genre, year and players for your games from libretro and LaunchBox, and the community rating from LaunchBox. No account is needed. With your own RomM server set up below, it can also read them from there, with descriptions. The list view shows them, and the Games tab can filter and sort by them.",
                   "New: facts from libretro, LaunchBox and RomM, plus a rating"),
            toggle("library.versions", "Organize game-versions",
                   "Group ROMs with region, revision or language suffixes under one title.", true),
            status("library.region", "Region order",
                   "Which region comes first where a game or a system has several: system names, pictures, titles from ScreenScraper.fr and which version is offered first. World comes right after your first region.",
                   "Opens the list of orders; the one chosen counts at once"),
            cycle("library.artregion", "Pictures follow",
                  "Which box art is taken for a game: the one of your first region, or the one of the region its file is from. It counts for pictures fetched from now on and for those already on the card.",
                  kArtRegion, PATSGUI_COUNT(kArtRegion)),
            cycle("library.language", "Description language",
                  "The language of the descriptions from ScreenScraper.fr, where it has them; else English. It counts for texts fetched from now on.",
                  kLanguage, PATSGUI_COUNT(kLanguage)),
            heading("library.romm.heading", "RomM"),
            status("library.romm", "Status",
                   "Your own RomM server (romm.app). When it is set up it comes before every other source: Game info reads the facts and descriptions of your games from it, and Prepare box art takes its covers first. Covers that are already there stay; Set different box art offers RomM's for a single game. Games are matched by their file name. Select this row to test the connection.",
                   "New: connection check, result in the row; without a server: opens the address entry"),
            status("library.romm.url", "Server",
                   "The address of your RomM server, for example http://192.168.1.20:8080. Plain http:// works only for an address on your home network; use https:// for anything else. Leave the entry empty to remove it.",
                   "New: on-screen keyboard entry"),
            status("library.romm.token", "API token",
                   "A Client API Token from your RomM server (Administration, Client API Tokens; RomM 4 or later). Give it the platforms.read, roms.read and me.read scopes. When a token is set, the user name and password are not used. It is kept in /media/fat/mister-pat/romm-settings.ini.",
                   "New: on-screen keyboard entry (masked)"),
            status("library.romm.user", "User name", "The user name of your RomM account. Used when no API token is set.",
                   "New: on-screen keyboard entry"),
            status("library.romm.password", "Password",
                   "The password of your RomM account. It is stored in the settings file on the card, which anyone with SSH or FTP access to the MiSTer can read. An API token with read-only scopes is the safer choice.",
                   "New: on-screen keyboard entry (masked)"),
            heading("library.tgdb.heading", "TheGamesDB"),
            status("library.tgdb", "Status",
                   "With a working API key, the Game options and the Disc tab use TheGamesDB: box art, screenshots and release year for PlayStation and Saturn discs, and up to four screenshots for games. Select this row to test your API key. Without a key, game options use local images or one Libretro screenshot.",
                   "Classic: key check, result as toast; value is the check status. Without a key: opens the key entry"),
            status("library.tgdb.key", "API key",
                   "Your TheGamesDB API key, free from thegamesdb.net. Select to enter it; it is tested at once and kept in /media/fat/mister-pat/thegamesdb-settings.ini. Leave the entry empty to remove it.",
                   "On-screen keyboard entry; a physical keyboard types into it"),
            toggle("library.tgdb.boxart", "Use as boxart source",
                   "When libretro has no cover for a game, ask TheGamesDB for one. Each game costs two requests of your monthly allowance, so a large library can use it up. Off means box art is never requested from TheGamesDB; Game options and the Disc tab still use it.",
                   false),
            heading("library.ss.heading", "ScreenScraper.fr"),
            toggle("library.ss.video", "Video previews",
                   "Play a short video of the selected game in the List view, taken from ScreenScraper.fr. It needs a free ScreenScraper account. Off means nothing is requested from ScreenScraper.",
                   false),
            status("library.ss.account", "Account",
                   "Shows whether your ScreenScraper login works. Select to check it again. The developer login of this software is read from /media/fat/mister-pat/screenscraper-fr-settings.ini.",
                   "Classic: checks the login again; value is the account state"),
            status("library.ss.user", "User name", "The user name of your own ScreenScraper account.",
                   "Classic: on-screen keyboard entry"),
            status("library.ss.password", "Password",
                   "The password of your ScreenScraper account. It is stored in the settings file on the card, which anyone with SSH or FTP access to the MiSTer can read, so use a password you use nowhere else.",
                   "Classic: on-screen keyboard entry (masked)"),
            cycle("library.ss.sound", "Video sound",
                  "The volume of the video previews: Off, 100%, 75%, 50%, 25% or 10%. This lowers the sound itself; the MiSTer's own volume is not changed. It takes effect with the next video you open. Off by default, because sound starting while you browse can be annoying.",
                  kVideoSound, PATSGUI_COUNT(kVideoSound)),
            cycle("library.ss.delay", "Preview delay",
                  "How long a game must stay selected before its video is looked up, in steps of 5 seconds up to 30. Nothing is requested while you scroll.",
                  kDelay, PATSGUI_COUNT(kDelay)),
            action("library.ss.videos", "Scraped videos",
                   "See the videos downloaded so far with the space they use, and delete one or all of them. Deleted videos are downloaded again when you stay on their game.",
                   "New: list of the cached videos with delete"),
            cycle("library.ss.storage", "Video storage limit",
                  "The most space downloaded videos may use on the card. The oldest videos are deleted first when the limit is reached. Unlimited still keeps some free space on the card.",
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
