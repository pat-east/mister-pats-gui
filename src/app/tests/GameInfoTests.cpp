// Game info (libretro facts): the Settings flow that downloads them, and the Games tab's filter dialog.

#include "app/GamesTab.h"
#include "app/Look.h"
#include "app/SearchHeader.h"
#include "ui-framework/render/soft/Canvas.h"
#include "ui-framework/render/soft/Font.h"
#include "ui-framework/render/soft/SoftPainter.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

enum { kStart = 0, kWorking = 1, kDone = 2 };

TEST(game_info_flow_runs_to_the_result) {
    Rig r;
    r.open("gamedata", "library.info");
    CHECK_EQ(r.id(), int(kStart));
    CHECK_EQ(r.lib().gameInfoStarts, 0);
    r.keys("start");
    CHECK_EQ(r.id(), int(kWorking));
    CHECK_EQ(r.lib().gameInfoStarts, 1);
    CHECK(r.cancellableBusy());
    r.wait(3.0f);
    CHECK_EQ(r.id(), int(kDone));
    ui::WizardResult *res = r.result();
    CHECK(res != nullptr);
    if (res) CHECK(res->tone == ui::Tone::Done);
    r.keys("a");
    CHECK(!r.active());
}

TEST(game_info_stop_keeps_what_was_saved) {
    Rig r;
    r.open("gamedata", "library.info");
    r.keys("start,b");
    CHECK_EQ(r.id(), int(kDone));
    ui::WizardResult *res = r.result();
    CHECK(res != nullptr);
    if (res) CHECK(res->tone == ui::Tone::Warning);
}

// The sources page: both databases are checked, A takes one off, and at least one has to stay.
TEST(game_info_asks_both_sources_by_default) {
    Rig r;
    r.open("gamedata", "library.info");
    r.keys("start");
    CHECK_EQ(r.lib().gameInfoSources, unsigned(kGameInfoLibretro | kGameInfoLaunchBox));
}

TEST(game_info_can_use_one_source_alone) {
    Rig r;
    r.open("gamedata", "library.info");
    r.keys("a,start");   // the first row (libretro) is unchecked
    CHECK_EQ(r.lib().gameInfoSources, unsigned(kGameInfoLaunchBox));
    Rig q;
    q.open("gamedata", "library.info");
    q.keys("down,a,start");   // the second row (LaunchBox)
    CHECK_EQ(q.lib().gameInfoSources, unsigned(kGameInfoLibretro));
}

TEST(game_info_needs_a_source) {
    Rig r;
    r.open("gamedata", "library.info");
    r.keys("a,down,a,start");
    CHECK_EQ(r.id(), int(kStart));
    CHECK_EQ(r.lib().gameInfoStarts, 0);
    r.keys("a,start");   // one back on: it goes on
    CHECK_EQ(r.id(), int(kWorking));
    CHECK_EQ(r.lib().gameInfoStarts, 1);
}

TEST(game_info_result_has_a_row_for_each_source) {
    Rig r;
    r.open("gamedata", "library.info");
    r.keys("start");
    r.wait(3.0f);
    CHECK_EQ(r.id(), int(kDone));
    ui::WizardResult *res = r.result();
    CHECK(res != nullptr);
    if (res) CHECK_EQ(int(res->rows.size()), 3);   // libretro, LaunchBox, and the rated games
}

// RomM is a third source, muted until the server is set up; once it is, it is checked like the others and has its rows in the result.
TEST(game_info_offers_romm_only_when_it_is_set_up) {
    {
        Rig r;
        r.open("gamedata", "library.info");
        r.keys("down,down,a,start");                 // A on the muted RomM row does nothing
        CHECK_EQ(r.lib().gameInfoSources, unsigned(kGameInfoLibretro | kGameInfoLaunchBox));
    }
    {
        Rig r;
        std::string error;
        r.lib().saveRommSetting("url", "http://nas:8080", error);
        r.lib().saveRommSetting("token", "rmm_abc", error);
        r.open("gamedata", "library.info");
        r.keys("start");
        CHECK_EQ(r.lib().gameInfoSources, unsigned(kGameInfoLibretro | kGameInfoLaunchBox | kGameInfoRomm));
        r.wait(3.0f);
        CHECK_EQ(r.id(), int(kDone));
        ui::WizardResult *res = r.result();
        CHECK(res != nullptr);
        if (res) CHECK_EQ(int(res->rows.size()), 5);   // libretro, LaunchBox, rated, RomM, found on RomM
    }
}

struct GamesScene {
    Rig rig;
    GamesTab tab;
    GamesScene() : tab(rig.services) {
        tab.openSystem(SystemId());
        tab.onShow();
    }
    void key(Event e) { tab.handle(e); }
};

TEST(filter_dialog_narrows_the_list_and_is_left_with_the_tab) {
    GamesScene s;
    const int all = s.rig.library.gameCount(SystemId());
    CHECK(all > 3);
    CHECK(!s.tab.locked());
    s.key(Event::X);                             // on a game X is the favorite (held): it must not open the filter
    CHECK(!s.tab.locked());
    s.key(Event::Start);                         // the cursor goes to the search field, from wherever it is
    s.key(Event::X);
    CHECK(s.tab.locked());                       // the dialog is open and holds the tab
    s.key(Event::Confirm);                       // Genre: its values
    s.key(Event::Down);                          // Platform (the first row is "Any")
    s.key(Event::Confirm);
    CHECK(s.tab.locked());                       // back at the menu
    s.key(Event::Back);
    CHECK(!s.tab.locked());
    const int platform = s.rig.library.gameCount(SystemId());
    CHECK(platform > 0 && platform < all);
    CHECK_EQ(s.rig.library.gameFilter().genre, std::string("Platform"));
    s.tab.onHide();                              // leaving the tab clears the filter for every other list
    CHECK(!s.rig.library.gameFilter().active());
    CHECK_EQ(s.rig.library.gameCount(SystemId()), all);
    s.tab.onShow();                              // and coming back restores it
    CHECK_EQ(s.rig.library.gameFilter().genre, std::string("Platform"));
}

TEST(start_goes_to_the_search_field_and_down_comes_back_to_the_same_game) {
    GamesScene s;
    for (int i = 0; i < 7; ++i) s.key(Event::Right);      // somewhere in the list
    s.key(Event::Down);
    s.key(Event::Start);
    CHECK(!s.tab.locked());                               // the keyboard did not open
    s.key(Event::Confirm);                                // A on the field opens it
    CHECK(s.tab.locked());
    s.key(Event::Back);
    CHECK(!s.tab.locked());
    s.key(Event::Down);                                   // back in the list, on the same game
    CHECK(s.tab.hints().size() > 3);                      // the list's hints (play, favorite, ...), not the search field's
}

TEST(filter_dialog_is_one_page_with_live_result_set_clear_and_clear_all) {
    GamesScene s;
    const int all = s.rig.library.gameCount(SystemId());
    s.key(Event::Start);
    s.key(Event::X);
    s.key(Event::Right);                         // to the values of Genre
    s.key(Event::Down);                          // Platform
    s.key(Event::Confirm);                       // set at once: the list behind it already follows
    CHECK_EQ(s.rig.library.gameFilter().genre, std::string("Platform"));
    CHECK(s.rig.library.gameCount(SystemId()) < all);
    s.key(Event::Confirm);                       // the value that is set, chosen again, clears it
    CHECK(!s.rig.library.gameFilter().active());
    s.key(Event::Confirm);                       // Platform again
    s.key(Event::Left);                          // to the filters
    s.key(Event::Down);                          // Players
    s.key(Event::Right);
    s.key(Event::Down);                          // "1" player
    s.key(Event::Confirm);
    CHECK(!s.rig.library.gameFilter().players.empty());
    s.key(Event::Y);                             // every filter off
    CHECK(!s.rig.library.gameFilter().active());
    CHECK(s.tab.locked());                       // the dialog stays open
    s.key(Event::Back);
    CHECK(!s.tab.locked());
}

TEST(filter_is_not_offered_without_game_info) {
    GamesScene s;
    s.rig.library.setGameInfoAvailable(false);
    s.key(Event::Start);
    s.key(Event::X);
    CHECK(!s.tab.locked());
}

TEST(filter_that_matches_nothing_says_so_and_x_still_opens_it) {
    GamesScene s;
    s.key(Event::Start);
    s.key(Event::X);
    s.key(Event::Down);                          // Players
    s.key(Event::Confirm);
    s.key(Event::Confirm);                       // "Any" (nothing changes)
    s.key(Event::Back);
    CHECK(!s.tab.locked());
    GameFilter f;
    f.genre = "Nothing";
    s.rig.library.setGameFilter(f);
    s.tab.update(0.0f);
    CHECK_EQ(s.rig.library.gameCount(SystemId()), 0);
    s.key(Event::X);
    CHECK(s.tab.locked());
}

TEST(sliding_view_is_the_fourth_view_and_moves_one_game_at_a_time) {
    GamesScene s;
    CHECK(s.rig.library.gamesView(false) == 0);
    for (int i = 0; i < 3; ++i) s.key(Event::Y);             // Grid, Small grid, List with details, Sliding view
    CHECK_EQ(s.rig.library.gamesView(false), 3);
    s.key(Event::Down);
    s.key(Event::Down);
    CHECK_EQ(s.tab.hints().empty(), false);
    s.key(Event::Right);                                       // a page: ten games
    s.key(Event::Y);                                           // and back to the first view
    CHECK_EQ(s.rig.library.gamesView(false), 0);
}

// While a video plays, the view must repaint only the video (TabView::redrawPreview), never the whole tab: the owner's device log
// showed 6 frames/s with a full repaint of 105 ms per video frame in the Sliding view and 21 frames/s with a 6 ms partial one in the
// List view. Both views are checked.
void videoRepaintsOnlyItself(int view, const char *name) {
    GamesScene s;
    ui::Font regular, bold;
    const char *r[] = {"/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
    const char *b[] = {"/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"};
    if (!regular.load({r[0], r[1]}) || !bold.load({b[0], b[1]})) return;   // no font on this machine: nothing to check
    ui::Theme theme(1920, 1080);
    LookSettings look;
    applyLook(theme, look);
    ui::Canvas canvas(1920, 1080);
    ui::SoftPainter painter(canvas, regular, bold);
    const ui::Rect content{0, 120, 1920, 860};
    s.tab.setViewForTest(view);
    for (float t = 0; t < 4.5f; t += 0.1f) {
        s.rig.library.update(0.1f);
        s.tab.update(0.1f);
        s.tab.draw(painter, theme, content);
    }
    s.rig.library.update(0.07f);
    s.tab.update(0.07f);
    ui::Rect damage;
    CHECK_MSG(s.rig.library.preview().playing, std::string(name) + ": the sample video is playing");
    CHECK_MSG(s.tab.redrawPreview(painter, theme, damage), std::string(name) + ": a video frame repaints by itself");
    CHECK_MSG(damage.w > 0 && damage.w < 1000, std::string(name) + ": and only a part of the screen");
}

TEST(no_video_repaints_over_the_filter_dialog) {
    GamesScene s;
    ui::Font regular, bold;
    const char *r[] = {"/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"};
    const char *b[] = {"/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"};
    if (!regular.load({r[0], r[1]}) || !bold.load({b[0], b[1]})) return;
    ui::Theme theme(1920, 1080);
    LookSettings look;
    applyLook(theme, look);
    ui::Canvas canvas(1920, 1080);
    ui::SoftPainter painter(canvas, regular, bold);
    s.tab.setViewForTest(3);
    for (float t = 0; t < 4.5f; t += 0.1f) {
        s.rig.library.update(0.1f);
        s.tab.update(0.1f);
        s.tab.draw(painter, theme, {0, 120, 1920, 860});
    }
    ui::Rect damage;
    CHECK(s.tab.redrawPreview(painter, theme, damage));   // the video runs
    s.key(Event::Start);
    s.key(Event::X);
    CHECK(s.tab.locked());
    CHECK(!s.tab.redrawPreview(painter, theme, damage));  // with the dialog open it must not paint over it
}

TEST(list_view_video_repaints_only_the_video) { videoRepaintsOnlyItself(2, "list"); }
TEST(sliding_view_video_repaints_only_the_video) { videoRepaintsOnlyItself(3, "sliding"); }

// A physical keyboard: S puts the cursor on the search field and opens the keyboard in one step, typed characters go in, Backspace
// deletes (it arrives as X), Enter is Done (it arrives as Start).
TEST(s_opens_the_search_and_a_physical_keyboard_types_into_it) {
    GamesScene s;
    CHECK(!s.tab.locked());
    CHECK(!s.tab.wantsText());
    s.key(Event::Search);                                  // from anywhere on the tab
    CHECK(s.tab.locked());                                 // the keyboard is open ...
    CHECK(s.tab.wantsText());                              // ... and the host lets the keyboard type
    s.key(textEvent('c'));
    s.key(textEvent('a'));
    s.key(textEvent('p'));
    s.key(Event::X);                                       // Backspace
    s.key(Event::Start);                                   // Enter: Done
    CHECK(!s.tab.locked());
    CHECK(!s.tab.wantsText());
    s.key(Event::Search);                                  // again: opens with what was typed
    CHECK(s.tab.wantsText());
    s.key(Event::Back);                                    // Escape: cancel
    CHECK(!s.tab.wantsText());
}

TEST(search_header_takes_typed_characters_and_reports_the_query_when_done) {
    Rig r;
    patsgui::SearchHeader h(r.library);
    patsgui::SearchHeader::Out out;
    CHECK(!h.handle(textEvent('a'), false, out));          // no keyboard open: a typed character is nobody's
    CHECK(!h.typing());
    CHECK(h.handle(Event::Search, false, out));
    CHECK(out == patsgui::SearchHeader::Out::FocusField);  // the tab puts its cursor on the field
    CHECK(h.typing());
    for (char c : std::string("Mario 64")) h.handle(textEvent(c), false, out);
    h.handle(Event::X, false, out);                        // Backspace deletes the 4
    CHECK(h.handle(Event::Start, false, out));
    CHECK(out == patsgui::SearchHeader::Out::Submitted);
    CHECK_EQ(h.query(), std::string("Mario 6"));
    CHECK(!h.typing());
}

TEST(a_text_entry_takes_physical_characters_within_its_limits) {
    ui::TextEntrySpec spec;
    spec.maxLength = 4;
    spec.live = true;
    ui::TextEntryDialog d(spec);
    CHECK(d.type('a') == ui::TextEntryResult::Changed);
    for (char c : std::string("bcde")) d.type(c);
    CHECK_EQ(d.value(), std::string("abcd"));              // the length limit applies as on the on-screen keys
    CHECK(d.type('f') == ui::TextEntryResult::None);
    d.type('\n');                                          // not printable: nothing
    CHECK_EQ(d.value(), std::string("abcd"));

    ui::TextEntrySpec pin;
    pin.numeric = true;
    pin.maxLength = 4;
    ui::TextEntryDialog n(pin);
    n.type('x');                                           // the number pad takes digits only
    n.type('7');
    n.type('-');
    CHECK_EQ(n.value(), std::string("7"));
}

}  // namespace
}  // namespace tt
