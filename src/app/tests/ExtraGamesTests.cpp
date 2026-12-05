// Settings -> Library -> Extra games: the list, what A / X / Y do on a row, the install and remove flows with their progress and result,
// and the rules that keep the card safe (nothing starts without a confirmation; Back never starts anything).

#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

SampleExtraGamesService &eg(Rig &r) { return r.ss.extraGames; }

// The row's A opens the list (a Content page above the three panes).
void openList(Rig &r, const std::string &state) {
    r.set("extragames.state", state);
    r.open("library", "library.extragames");
}

TEST(extra_games_row_opens_the_list) {
    Rig r;
    openList(r, "mixed");
    CHECK(r.active());
    CHECK(r.top() != nullptr);
    if (r.top()) CHECK(r.top()->presentation() == PagePresentation::Content);
    CHECK(r.hasHint(ui::HintKey::B));
    r.draw();
}

TEST(extra_games_hints_follow_the_selected_row) {
    Rig r;
    openList(r, "mixed");
    // first row: installed, needs its disk image: A opens the details, X removes
    CHECK_EQ(r.hintWord(ui::HintKey::A), std::string("Details"));
    CHECK(r.hasHint(ui::HintKey::X));
    r.keys("down");   // second row: not installed
    CHECK_EQ(r.hintWord(ui::HintKey::A), std::string("Install"));
    CHECK(!r.hasHint(ui::HintKey::X));
    CHECK_EQ(r.hintWord(ui::HintKey::Y), std::string("Details"));
}

TEST(extra_games_install_needs_the_confirmation_and_back_starts_nothing) {
    Rig r;
    openList(r, "mixed");
    r.keys("down,a");   // the dialog
    CHECK_EQ(r.calls("install"), 0);
    CHECK_EQ(eg(r).calls.size() > 0 ? int(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("install:killer-instinct-2"))) : 0, 0);
    r.keys("b");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("install:killer-instinct-2")) == 0);
    r.keys("a");   // a again: the dialog, now A
    r.keys("a");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("install:killer-instinct-2")) == 1);
}

TEST(extra_games_install_runs_to_a_result_and_the_list_follows) {
    Rig r;
    openList(r, "mixed");
    r.keys("down,a,a");
    CHECK(eg(r).work().busy());
    r.wait(1.0f);
    CHECK(eg(r).work().busy());
    r.wait(3.0f);
    CHECK(!eg(r).work().busy());
    CHECK(eg(r).work().state == ExtraGamesWork::State::Done);
    r.keys("a");   // the result page closes
    const auto games = eg(r).games();
    CHECK_EQ(int(games.size()), 2);
    if (games.size() == 2) CHECK(games[1].install == ExtraGame::Install::Installed);
    r.draw();
}

TEST(extra_games_a_ready_game_is_played_and_a_game_that_is_not_ready_is_not) {
    Rig r;
    openList(r, "ready");
    CHECK_EQ(r.hintWord(ui::HintKey::A), std::string("Play"));
    r.keys("a");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("play:killer-instinct")) == 1);
    Rig m;
    openList(m, "mixed");
    m.keys("a");   // the first row needs its disk image: A opens details, it does not start the game
    CHECK(std::count(eg(m).calls.begin(), eg(m).calls.end(), std::string("play:killer-instinct")) == 0);
}

TEST(extra_games_remove_asks_first_and_names_the_shared_core) {
    Rig r;
    openList(r, "ready");
    r.keys("x");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("remove:killer-instinct")) == 0);
    r.keys("b");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("remove:killer-instinct")) == 0);
    r.keys("x,a");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("remove:killer-instinct")) == 1);
    r.wait(1.0f);
    r.keys("a");
    CHECK(eg(r).work().state == ExtraGamesWork::State::Done);
}

TEST(extra_games_y_opens_details_on_every_row_and_a_there_checks_again) {
    Rig r;
    openList(r, "mixed");
    const size_t before = r.depth();
    r.keys("y");
    CHECK_EQ(int(r.depth()), int(before + 1));
    const long refreshes = std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("refresh"));
    r.keys("a");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("refresh")) == refreshes + 1);
    r.draw();
    r.keys("b");
    CHECK_EQ(int(r.depth()), int(before));
}

TEST(extra_games_cancel_before_the_card_is_touched_stops_the_install) {
    Rig r;
    openList(r, "mixed");
    r.keys("down,a,a");
    CHECK(eg(r).work().busy());
    r.keys("b");
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("cancel")) >= 1);
}

TEST(extra_games_an_empty_catalog_says_so) {
    Rig r;
    openList(r, "empty");
    CHECK(r.active());
    r.draw();
    r.keys("a,y,x");   // nothing to act on, nothing happens
    CHECK(eg(r).calls.size() <= 1);
    r.keys("b");
    CHECK(!r.active());
}

TEST(extra_games_the_gui_closing_leaves_nothing_started) {
    Rig r;
    openList(r, "mixed");
    r.keys("down,a");   // the dialog is open
    r.guiCloses();
    CHECK(std::count(eg(r).calls.begin(), eg(r).calls.end(), std::string("install:killer-instinct-2")) == 0);
}

}  // namespace
}  // namespace tt
