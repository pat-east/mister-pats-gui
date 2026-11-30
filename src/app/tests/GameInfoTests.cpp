// Game info (libretro facts): the Settings flow that downloads them, and the Games tab's filter dialog.

#include "app/GamesTab.h"
#include "app/Look.h"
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
    r.open("library", "library.info");
    CHECK_EQ(r.id(), int(kStart));
    CHECK_EQ(r.lib().gameInfoStarts, 0);
    r.keys("a");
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
    r.open("library", "library.info");
    r.keys("a,b");
    CHECK_EQ(r.id(), int(kDone));
    ui::WizardResult *res = r.result();
    CHECK(res != nullptr);
    if (res) CHECK(res->tone == ui::Tone::Warning);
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

}  // namespace
}  // namespace tt
