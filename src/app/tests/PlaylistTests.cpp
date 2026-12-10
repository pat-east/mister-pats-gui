// Game playlists (docs: _vnext/vnext.md, "Game playlists"): the curated icon set, the editor (typed on a physical keyboard too), the
// "Add to..." list on a game tab, the Playlists tab, and the tab row. On the SampleLibrary (which keeps playlists in memory).

#include <algorithm>
#include <memory>

#include "app/PatsGui.h"
#include "app/PlaylistEditor.h"
#include "app/PlaylistIcons.h"
#include "app/SampleLibrary.h"
#include "app/Strings.h"
#include "app/settings/SampleSettingsServices.h"
#include "app/tests/Test.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/Text.h"

namespace tt {
namespace {

using namespace patsgui;

void strings() {
    static bool done = false;
    if (done) return;
    done = true;
    ui::registerFrameworkStrings();
    registerStrings();
}

std::vector<std::string> names(const std::vector<PlaylistInfo> &lists) {
    std::vector<std::string> out;
    for (const PlaylistInfo &l : lists) out.push_back(l.name);
    return out;
}

void type(PlaylistEditor &e, const std::string &text) {
    for (char c : text) e.handle(textEvent(c));
}

TEST(playlists_icon_set_is_complete_and_every_icon_exists) {
    CHECK_EQ(kPlaylistIconCount, 192);
    CHECK_EQ(std::string(playlistIcons()[0]), std::string(kDefaultPlaylistIcon));
    for (int i = 0; i < kPlaylistIconCount; ++i) {
        CHECK_MSG(ui::BootstrapIcon(playlistIcons()[i], 24, 24).valid(), playlistIcons()[i]);
        CHECK_EQ(playlistIconIndex(playlistIcons()[i]), i);   // no name twice
    }
    CHECK(ui::BootstrapIcon(kFavoritesIcon, 24, 24).valid());
    CHECK(ui::BootstrapIcon(kRecentIcon, 24, 24).valid());
    CHECK(ui::BootstrapIcon("bookmarks", 24, 24).valid());   // the tab's icon
    CHECK_EQ(playlistIconIndex("nope"), -1);
}

TEST(playlists_library_order_built_in_first_then_by_name) {
    SampleLibrary lib;
    std::string id;
    CHECK(lib.createPlaylist("alpha", "heart", id) == PlaylistResult::Ok);
    const std::vector<PlaylistInfo> lists = lib.playlists();
    CHECK(names(lists) == (std::vector<std::string>{"Favorites", "Recently played", "alpha", "Co-op night", "Road trip"}));
    CHECK(lists[0].builtIn && lists[1].builtIn && !lists[2].builtIn);
    CHECK_EQ(lists[0].icon, std::string("star"));
    CHECK_EQ(lists[1].icon, std::string("clock-history"));
    CHECK(lib.hasUserPlaylists());
}

TEST(playlists_library_name_rules_and_built_in_lists_stay_put) {
    SampleLibrary lib;
    std::string clean, id;
    CHECK(lib.checkPlaylistName("  Mix ", clean) == PlaylistResult::Ok && clean == "Mix");
    CHECK(lib.checkPlaylistName("", clean) == PlaylistResult::Empty);
    CHECK(lib.checkPlaylistName("favorites", clean) == PlaylistResult::Reserved);
    CHECK(lib.checkPlaylistName("RECENTLY PLAYED", clean) == PlaylistResult::Reserved);
    CHECK(lib.checkPlaylistName("road TRIP", clean) == PlaylistResult::Exists);
    CHECK(lib.checkPlaylistName(std::string(33, 'x'), clean) == PlaylistResult::TooLong);
    CHECK(lib.createPlaylist("Favorites", "", id) == PlaylistResult::Reserved);
    CHECK(lib.renamePlaylist(kFavoritesList, "Faves") == PlaylistResult::NotFound);   // not a user list: nothing to rename
    CHECK(lib.deletePlaylist(kRecentList) == PlaylistResult::NotFound);
    CHECK(lib.addToPlaylist({"x", "1"}, kRecentList) == PlaylistResult::Reserved);    // Recently played fills itself
}

TEST(playlists_library_add_remove_and_which_lists_hold_a_game) {
    SampleLibrary lib;
    const GameInfo g = lib.favorites().front();                      // a game that is already a favorite
    std::vector<std::string> have = lib.playlistsWithGame(g.ref);
    CHECK(std::find(have.begin(), have.end(), std::string(kFavoritesList)) != have.end());
    CHECK(lib.addToPlaylist(g.ref, kFavoritesList) == PlaylistResult::Duplicate);
    std::string id;
    CHECK(lib.createPlaylist("Mix", "", id) == PlaylistResult::Ok);
    CHECK(lib.addToPlaylist(g.ref, id) == PlaylistResult::Ok);
    CHECK(lib.addToPlaylist(g.ref, id) == PlaylistResult::Duplicate);
    CHECK_EQ(lib.playlistGames(id).size(), size_t(1));
    have = lib.playlistsWithGame(g.ref);
    CHECK_EQ(have.size(), size_t(2));
    CHECK(lib.removeFromPlaylist(g.ref, id) == PlaylistResult::Ok);
    CHECK_EQ(lib.playlistGames(id).size(), size_t(0));
    CHECK(lib.deletePlaylist(id) == PlaylistResult::Ok);
    CHECK(lib.playlistGames(id).empty());
}

TEST(playlists_editor_create_typed_on_a_physical_keyboard) {
    strings();
    SampleLibrary lib;
    PlaylistEditor e(lib);
    PlaylistEditor::Spec spec;
    spec.title = ui::Text::key("playlist.new.title");
    spec.button = ui::Text::key("playlist.new.createAndAdd");
    e.open(spec);
    CHECK(e.isOpen() && !e.wantsText());
    e.handle(Event::Confirm);                 // the name: A opens the keyboard
    CHECK(e.wantsText());                     // typed characters now arrive (the host asks wantsText)
    type(e, "Mix");
    e.handle(Event::Start);                   // Enter = Done
    CHECK(!e.wantsText());
    CHECK(e.hints().front().key == ui::HintKey::Dpad);   // the icon grid has the focus: the D-pad moves in it
    e.handle(Event::Right);
    e.handle(Event::Confirm);                 // choose the second icon
    CHECK_EQ(e.icon(), std::string(playlistIcons()[1]));
    for (int i = 0; i < 30; ++i) e.handle(Event::Down);   // down through the 24 icon rows to the button
    CHECK(e.handle(Event::Confirm) == PlaylistEditor::Out::Done);
    CHECK_EQ(e.name(), std::string("Mix"));
}

TEST(playlists_editor_start_takes_the_icon_and_finishes) {
    strings();
    SampleLibrary lib;
    PlaylistEditor e(lib);
    PlaylistEditor::Spec spec;
    spec.button = ui::Text::key("playlist.new.create");
    e.open(spec);
    e.handle(Event::Confirm);
    type(e, "Mix");
    e.handle(Event::Start);                                    // keyboard done: the cursor is on the icons
    e.handle(Event::Right); e.handle(Event::Right);
    bool startHint = false;
    for (const ui::Hint &h : e.hints()) startHint = startHint || h.key == ui::HintKey::Start;
    CHECK(startHint);                                          // the bar says Start finishes
    CHECK(e.handle(Event::Start) == PlaylistEditor::Out::Done);
    CHECK_EQ(e.icon(), std::string(playlistIcons()[2]));       // the icon under the cursor, without pressing A first
}

TEST(playlists_editor_button_stays_inactive_until_the_name_is_valid) {
    strings();
    SampleLibrary lib;
    PlaylistEditor e(lib);
    PlaylistEditor::Spec spec;
    spec.button = ui::Text::key("playlist.new.create");
    e.open(spec);
    for (int i = 0; i < 30; ++i) e.handle(Event::Down);   // to the button with no name
    CHECK(e.handle(Event::Confirm) == PlaylistEditor::Out::None);   // inactive
    for (int i = 0; i < 30; ++i) e.handle(Event::Up);        // back up to the name
    e.handle(Event::Confirm);
    type(e, "favorites");
    e.handle(Event::Start);                   // a reserved name: the keyboard closes, the name is rejected
    for (int i = 0; i < 30; ++i) e.handle(Event::Down);
    CHECK(e.handle(Event::Confirm) == PlaylistEditor::Out::None);
    CHECK(e.handle(Event::Back) == PlaylistEditor::Out::Cancelled);
    CHECK(!e.isOpen());
}

TEST(playlists_the_playlists_tab_opens_a_list_and_back_returns_to_the_tiles) {
    strings();
    SampleLibrary lib;
    Services services{lib};
    std::unique_ptr<TabView> tab = tabFactory(Tab::Playlists)(services);
    tab->onShow();
    CHECK(tab->handle(Event::Confirm));                         // opens the list under the cursor
    bool named = false;
    for (const ui::Hint &h : tab->hints()) named = named || (h.key == ui::HintKey::B && h.action.str() == "Back to playlists");
    CHECK(named);                                               // the list names B as "Back to playlists"
    CHECK(tab->handle(Event::Back));                            // back to the tiles
    bool open = false;
    for (const ui::Hint &h : tab->hints()) open = open || (h.key == ui::HintKey::A && h.action.str() == "Open");
    CHECK(open);
}

TEST(playlists_hold_x_with_playlists_opens_add_to_and_a_choice_adds_the_game) {
    strings();
    SampleLibrary lib;
    Services services{lib};
    std::unique_ptr<TabView> tab = tabFactory(Tab::Home)(services);
    tab->onShow();
    CHECK(!tab->favoriteKey().empty());
    CHECK(!tab->locked());
    tab->handle(Event::XHold);
    CHECK(tab->locked());                                       // the "Add to..." list is open
    bool choose = false;
    for (const ui::Hint &h : tab->hints()) choose = choose || h.key == ui::HintKey::A;
    CHECK(choose);
    tab->handle(Event::Down);                                   // Favorites -> Co-op night (by name)
    const size_t before = lib.playlistGames(lib.playlists()[2].id).size();
    tab->handle(Event::Confirm);
    CHECK(!tab->locked());
    CHECK_EQ(lib.playlistGames(lib.playlists()[2].id).size(), before + 1);
}

TEST(playlists_hold_x_without_playlists_still_opens_add_to_with_favorites_and_create) {
    strings();
    SampleLibrary lib;
    for (const PlaylistInfo &l : lib.playlists())
        if (!l.builtIn) lib.deletePlaylist(l.id);
    CHECK(!lib.hasUserPlaylists());
    Services services{lib};
    std::unique_ptr<TabView> tab = tabFactory(Tab::Home)(services);
    tab->onShow();
    bool addTo = false;
    for (const ui::Hint &h : tab->hints()) addTo = addTo || h.action.str() == "Add to...";
    CHECK(addTo);                                               // the hint says it before anything is held
    tab->handle(Event::XHold);
    CHECK(tab->locked());                                       // the list: Favorites and Create new playlist...
    const GameInfo g = lib.recents().front();
    const bool wasFavorite = std::find(lib.playlistsWithGame(g.ref).begin(), lib.playlistsWithGame(g.ref).end(), std::string(kFavoritesList)) != lib.playlistsWithGame(g.ref).end();
    if (!wasFavorite) {
        tab->handle(Event::Confirm);                            // the cursor starts on Favorites: A adds it
        CHECK(!tab->locked());
        std::vector<std::string> have = lib.playlistsWithGame(g.ref);
        CHECK(std::find(have.begin(), have.end(), std::string(kFavoritesList)) != have.end());
    }
}

TEST(playlists_the_tab_row_follows_the_playlists_and_the_settings) {
    strings();
    SampleLibrary lib;
    SampleSettingsServices ss;
    Services services{lib};
    services.settings = &ss.services();
    patsgui::State state;
    state.tab = Tab::Home;
    patsgui::attach(state, services);
    auto shown = [&] { auto v = visibleTabs(state); return std::find(v.begin(), v.end(), Tab::Playlists) != v.end(); };
    auto favs = [&] { auto v = visibleTabs(state); return std::find(v.begin(), v.end(), Tab::Favorites) != v.end(); };
    patsgui::update(state, 0.0f);
    CHECK(shown());                                             // the sample has playlists
    CHECK(favs());
    ss.interfaceUi.setShowPlaylistsTab(false);
    ss.interfaceUi.setShowFavoritesTab(false);
    patsgui::update(state, 0.0f);
    CHECK(!shown());
    CHECK(!favs());
    ss.interfaceUi.setShowPlaylistsTab(true);
    for (const PlaylistInfo &l : lib.playlists())
        if (!l.builtIn) lib.deletePlaylist(l.id);
    patsgui::update(state, 0.0f);
    CHECK(!shown());                                            // no playlist of the user's: no tab, however the setting stands
}

}  // namespace
}  // namespace tt
