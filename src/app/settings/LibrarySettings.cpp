#include "app/settings/LibrarySettings.h"
#include <algorithm>
#include "app/settings/extragames/ExtraGamesPages.h"

#include "app/settings/StandardPages.h"
#include "app/settings/library/LibraryPages.h"
#include "app/settings/library/Values.h"

namespace patsgui {
namespace {

using namespace menu;

// The orders of "Region order" (Game data), as library::regionOrders() lists their codes.
PATSGUI_OPTIONS(kRegion, {"settings.opt.useujp", "USA, Europe, JP"}, {"settings.opt.usjpeu", "USA, JP, Europe"}, {"settings.opt.euusjp", "Europe, USA, JP"},
     {"settings.opt.eujpus", "Europe, JP, USA"}, {"settings.opt.jpuseu", "JP, USA, Europe"}, {"settings.opt.jpeuus", "JP, Europe, USA"});
static_assert(PATSGUI_COUNT(kRegion) == 6, "one label for every order");

const char *regionOrderKey(const LibraryService &s) { return kRegion[library::codeIndex(library::regionOrders(), s.regionOrder())].key; }

// A list to pick from, not a row that steps: every change reads the lists anew, which takes a while.
void openRegionOrder(LibraryService &s, PageStack &pages) {
    ChoiceSpec spec;
    spec.title = ui::Text::key("settings.library.region");
    for (const MenuOption &option : kRegion) spec.items.push_back({ui::Text::key(option.key), {}});
    spec.current = library::codeIndex(library::regionOrders(), s.regionOrder());
    LibraryService *service = &s;
    spec.onChosen = [service](int index, PageStack &) {
        const std::string order = library::codeAt(library::regionOrders(), index);
        if (order != service->regionOrder()) service->setRegionOrder(order);
    };
    pages.push(std::unique_ptr<SettingsPage>(new ChoicePage(spec)));
}

// The Classic rows of this category, in Classic's order (src/legacy/SettingsScreen.cpp buildRows()).
const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory library{"library", "Library", Cond::Always, {}};
        library.rows = {
            action("library.build", "Build game list",
                   "Search connected drives for games and save a list the menus can load quickly. Run this after adding or removing games.",
                   "Classic: starts the game-list scan (onBuildDatabase)"),
            action("library.folders", "Game folders",
                   "Choose where your games are read from: the SD card, USB drives and folders you add, such as a network share.",
                   "New: the game folders (Library -> Game folders)"),
            action("library.boxart", "Prepare box art",
                   "Download missing covers and make copies sized for each view. Covers already on your drives are kept.",
                   "Classic: starts the artwork job (onFetchArtwork)"),
            action("library.missing", "Missing box art",
                   "The games none of libretro, RomM, TheGamesDB and ScreenScraper.fr had a cover for. Try one or all of them again.",
                   "New: list of the games without a cover, with the way to ask again"),
            action("library.reload", "Reload saved game list",
                   "Reload the saved game list and rebuild the box-art index for the next startup. This does not search for newly added games.",
                   "Classic: reloads at once, shows a toast"),
            action("library.arcade", "Arcade game status",
                   "See which Arcade games are ready to launch and why others are unavailable.",
                   "Classic: opens the Arcade status screen (onManageArcade)"),
            action("library.playlists", "Game playlists",
                   "Make your own lists of games, next to Favorites. Add a game to a list by holding X on it.",
                   "New: playlists of games from any system"),
        };
        // Extra Cores are held back from releases until the owner has tested them on a device (see _vnext/EXTRA-CORES.md); the pages and the
        // service stay built and tested, only the row that opens them is missing.
        if (extragames::kShownInSettings) {
            const auto at = std::find_if(library.rows.begin(), library.rows.end(), [](const auto &r) { return r.id == "library.arcade"; });
            library.rows.insert(at,
            action("library.extragames", "Extra Cores",
                   "Cores and games that the official updates do not include, with a guided setup for each one. The GUI installs the core and the game's MRA and tells you which game files you still need. It never provides game files.",
                   "New: the list of extra cores (Library -> Extra Cores)"));
        }
        return library;
    }();
    return category;
}

void strings(ui::Catalog &c) {
    registerTable(c, table());   // the Game data category (GameDataSettings.cpp) registers its own table
    registerOptions(c, kRegion, PATSGUI_COUNT(kRegion));
    library::registerPageStrings(c);
    library::registerPlaylistsStrings(c);
    library::registerGameFoldersStrings(c);
    extragames::registerStrings(c);
    // Notices (Classic: Context::notify in SettingsScreen.cpp, with its seconds)
    c.set("settings.library.reload.working", "Reloading the saved game list\xE2\x80\xA6");
    c.set("settings.library.reload.done", "Saved game list loaded");
    c.set("settings.library.tgdb.checking", "Checking TheGamesDB API key\xE2\x80\xA6");
    c.set("settings.library.tgdb.works", "TheGamesDB key works: {1}.");
    c.set("settings.library.romm.checking", "Checking your RomM server\xE2\x80\xA6");
    c.set("settings.library.romm.works", "RomM connected: {1}.");
    c.set("settings.library.romm.failed", "RomM: {1}.");
}

}  // namespace

std::vector<VisibleRow> LibrarySettings::rows(const MenuState &state) const { return visibleRows(table(), state); }

// The real value of a Switch (0/1) or of a cycling row (its option index), from the service. Classic reads the same
// Preferences getters in the row's value lambda (SettingsScreen.cpp:309, 663, 695, 709, 717, 724).
int LibrarySettings::current(const std::string &rowId) const {
    LibraryService *s = service();
    if (!s) return kNoValue;                                    // no service: the tab keeps the value in memory
    if (rowId == "library.versions") return s->organizeGameVersions() ? 1 : 0;
    if (rowId == "library.tgdb.boxart") return s->theGamesDbBoxart() ? 1 : 0;
    if (rowId == "library.ss.video") return s->screenScraperEnabled() ? 1 : 0;
    if (rowId == "library.ss.sound") return library::volumeIndex(s->screenScraperVolume());
    if (rowId == "library.language") return library::codeIndex(library::languages(), s->language());
    if (rowId == "library.artregion") return s->artRegionFromFile() ? 1 : 0;
    if (rowId == "library.ss.delay") return library::delayIndex(s->screenScraperDelay());
    if (rowId == "library.ss.storage") return library::storageIndex(s->screenScraperStorageLimitMb());
    return kNoValue;
}

// The same Preferences setters Classic calls (SettingsScreen.cpp:310, 664, 704, 713, 720, 734). The tab has already
// stepped its in-memory value; the service validates and stores.
void LibrarySettings::changed(const std::string &rowId, int value) {
    LibraryService *s = service();
    if (!s) return;
    if (rowId == "library.versions") s->setOrganizeGameVersions(value != 0);   // + Context::onGameVersionSettingChanged (the adapter)
    else if (rowId == "library.tgdb.boxart") s->setTheGamesDbBoxart(value != 0);
    else if (rowId == "library.ss.video") s->setScreenScraperEnabled(value != 0);   // on: forgetAccount + checkAccount; off: preview.stop()
    else if (rowId == "library.ss.sound") s->setScreenScraperVolume(library::volumeAt(value));
    else if (rowId == "library.language") s->setLanguage(library::codeAt(library::languages(), value));
    else if (rowId == "library.artregion") s->setArtRegionFromFile(value != 0);
    else if (rowId == "library.ss.delay") s->setScreenScraperDelay(library::delayAt(value));
    else if (rowId == "library.ss.storage") s->setScreenScraperStorageLimitMb(library::storageAt(value));
}

// What the rows show that the service knows (Classic draws these from closures at every frame), and the one
// per-frame hook of Classic's Settings screen for this category (SettingsScreen.cpp:1002-1012).
bool LibrarySettings::update(float deltaSeconds) {
    LibraryService *s = service();
    if (!s || !attached()) return false;
    s->update(deltaSeconds);
    if (ExtraGamesService *e = usable(env().services.extraGamesService)) e->update(deltaSeconds);
    MenuState &st = env().state;
    bool changed = false;
    auto setStatus = [&](const char *id, const std::string &text) {
        std::string &slot = st.status[id];
        if (slot != text) { slot = text; changed = true; }
    };
    const TheGamesDbStatus tg = s->theGamesDb();
    setStatus("library.tgdb", tg.text);
    setStatus("library.tgdb.key", library::keyText(tg.configured));
    // Checking -> Success: "TheGamesDB key works: <status>." for 7 s. Failures have no notice, only the row text.
    if (previousTgdb_ == TheGamesDbStatus::State::Checking && tg.state == TheGamesDbStatus::State::Success)
        env().pages.toast(ui::Text::data(ui::format("settings.library.tgdb.works", {tg.text})), 7.0f);
    previousTgdb_ = tg.state;
    const RommStatus romm = s->romm();
    setStatus("library.romm", romm.text);
    setStatus("library.romm.url", library::serverText(romm.server));
    setStatus("library.romm.token", library::keyText(romm.tokenSet));
    setStatus("library.romm.user", library::userText(romm.user));
    setStatus("library.romm.password", library::passwordText(romm.passwordSet));
    // Checking -> the answer: a notice either way (the row keeps the text), so a test started from an entry page is seen.
    if (previousRomm_ == RommStatus::State::Checking && romm.state != RommStatus::State::Checking && romm.configured) {
        if (romm.state == RommStatus::State::Ok) env().pages.toast(ui::Text::data(ui::format("settings.library.romm.works", {romm.text})), 7.0f);
        else if (romm.state != RommStatus::State::NotChecked) env().pages.toast(ui::Text::data(ui::format("settings.library.romm.failed", {romm.text})), 7.0f);
    }
    previousRomm_ = romm.state;
    setStatus("library.region", ui::Catalog::get().tr(regionOrderKey(*s)));
    setStatus("library.ss.account", library::accountValueText(s->account()));
    setStatus("library.ss.user", library::userText(s->screenScraperUser()));
    setStatus("library.ss.password", library::passwordText(s->screenScraperPasswordSet()));
    return changed;
}

bool LibrarySettings::activate(const std::string &rowId, PageStack &pages) {
    if (rowId == "library.playlists") { library::openPlaylists(env().library, pages); return true; }   // works on the Library, no service needed
    LibraryService *s = service();
    if (!s) return false;   // no service: the plain first level
    if (rowId == "library.build") { library::openScanIntro(*s, pages); return true; }
    if (rowId == "library.region") { openRegionOrder(*s, pages); return true; }
    if (rowId == "library.folders") { library::openGameFolders(*s, pages); return true; }
    if (rowId == "library.boxart") { library::openArtworkOffer(*s, pages); return true; }
    if (rowId == "library.info") { library::openGameInfo(*s, pages); return true; }
    if (rowId == "library.reload") {   // SettingsScreen.cpp:292-300; the whole thing blocks, as in Classic
        pages.toast(ui::Text::key("settings.library.reload.working"), 6.0f);
        s->reloadSavedGameList();
        pages.toast(ui::Text::key("settings.library.reload.done"));
        return true;
    }
    if (rowId == "library.extragames") {
        ExtraGamesService *e = usable(env().services.extraGamesService);
        if (!e) return false;
        extragames::openExtraGames(*e, pages);
        return true;
    }
    if (rowId == "library.arcade") {
        if (!env().openArcadeStatus) return false;
        env().openArcadeStatus();   // Classic: App::openArcadeGames(); here the Arcade tab's status screen
        return true;
    }
    if (rowId == "library.tgdb") {   // SettingsScreen.cpp:317-326
        const TheGamesDbStatus t = s->theGamesDb();
        if (!t.configured) library::openTheGamesDbKeyEntry(*s, pages);   // no key yet: the way to give one is right here
        else if (!s->startTheGamesDbCheck()) pages.toast(ui::Text::data(s->theGamesDb().text), 5.0f);
        else pages.toast(ui::Text::key("settings.library.tgdb.checking"), 4.0f);
        return true;
    }
    if (rowId == "library.tgdb.key") { library::openTheGamesDbKeyEntry(*s, pages); return true; }
    if (rowId == "library.romm") {
        const RommStatus r = s->romm();
        if (r.server.empty()) library::openRommEntry(*s, pages, "url");          // nothing set up: the address is the first thing to give
        else if (!r.configured) library::openRommEntry(*s, pages, "token");      // an address without a login: the token comes next
        else if (!s->startRommCheck()) pages.toast(ui::Text::data(s->romm().text), 5.0f);
        else pages.toast(ui::Text::key("settings.library.romm.checking"), 4.0f);
        return true;
    }
    if (rowId == "library.romm.url") { library::openRommEntry(*s, pages, "url"); return true; }
    if (rowId == "library.romm.token") { library::openRommEntry(*s, pages, "token"); return true; }
    if (rowId == "library.romm.user") { library::openRommEntry(*s, pages, "user"); return true; }
    if (rowId == "library.romm.password") { library::openRommEntry(*s, pages, "password"); return true; }
    if (rowId == "library.missing") { library::openMissingCovers(*s, pages); return true; }
    if (rowId == "library.ss.videos") { library::openScrapedVideos(*s, pages); return true; }
    if (rowId == "library.ss.account") { s->checkAccount(); return true; }   // forgetAccount() + checkAccount()
    if (rowId == "library.ss.user") { library::openAccountEntry(*s, pages, true); return true; }
    if (rowId == "library.ss.password") { library::openAccountEntry(*s, pages, false); return true; }
    return false;
}

std::vector<std::string> LibrarySettings::pageIds() const {
    std::vector<std::string> ids = library::pageIds();
    for (const std::string &id : extragames::pageIds()) ids.push_back(id);
    return ids;
}

bool LibrarySettings::openPage(const std::string &pageId, PageStack &pages) {
    if (ExtraGamesService *e = usable(env().services.extraGamesService))
        if (extragames::openPage(*e, pages, pageId)) return true;
    LibraryService *s = service();
    return s && library::openPage(*s, pages, pageId);
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(LibrarySettings, strings);

}  // namespace patsgui
