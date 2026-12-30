// The keyboard as a primary input: the number keys and F keys go to the n-th tab that is shown, and Settings -> Help & Support -> Keyboard lists the keys.
// (Which key is which pad button is src/host/KeyboardMap.h, checked in tests/keyboard_map_test.cpp.)

#include <algorithm>

#include "app/PatsGui.h"
#include "app/SampleLibrary.h"
#include "app/SettingsTab.h"
#include "app/Strings.h"
#include "app/settings/SampleSettingsServices.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"
#include "ui-framework/kit/Text.h"

namespace tt {
namespace {

using namespace patsgui;

struct KeyRig {
    SampleLibrary lib;
    SampleSettingsServices ss;
    Services services{lib};
    patsgui::State state;
    KeyRig() {
        static bool done = false;
        if (!done) { done = true; ui::registerFrameworkStrings(); registerStrings(); }
        services.settings = &ss.services();
        state.tab = Tab::Home;
        patsgui::attach(state, services);
        patsgui::update(state, 0.0f);
    }
    void press(Event e) { patsgui::handle(state, e); patsgui::update(state, 0.1f); }
};

TEST(number_keys_go_to_the_nth_tab_of_the_row) {
    KeyRig r;
    const std::vector<Tab> row = visibleTabs(r.state);
    CHECK(row.size() >= size_t(3));
    for (size_t i = 0; i < row.size() && i < 9; ++i) {
        r.press(tabNumberEvent(int(i) + 1));
        CHECK_MSG(r.state.tab == row[i], "tab " + std::to_string(i + 1) + " is not the " + std::to_string(i + 1) + ". tab of the row");
    }
}

TEST(number_keys_follow_the_tabs_that_are_shown) {
    KeyRig r;
    r.state.hidden[int(Tab::Disc)] = true;   // no disc drive set up: the row has no Disc tab
    const std::vector<Tab> row = visibleTabs(r.state);
    CHECK(std::find(row.begin(), row.end(), Tab::Disc) == row.end());
    r.press(tabNumberEvent(2));
    CHECK(r.state.tab == row[1]);
    CHECK(r.state.tab != Tab::Disc);
}

TEST(a_number_beyond_the_last_tab_does_nothing) {
    KeyRig r;
    r.press(tabNumberEvent(1));
    const Tab before = r.state.tab;
    r.press(tabNumberEvent(9));
    if (visibleTabs(r.state).size() < 9) CHECK(r.state.tab == before);
}

TEST(help_support_opens_a_window_that_a_closes) {
    Rig r;
    r.open("help", "help.support");
    CHECK_EQ(r.stack().size(), size_t(1));
    r.keys("a");
    CHECK_EQ(r.stack().size(), size_t(0));
}

TEST(help_report_opens_a_window_that_b_closes) {
    Rig r;
    r.open("help", "help.report");
    CHECK_EQ(r.stack().size(), size_t(1));
    r.keys("b");
    CHECK_EQ(r.stack().size(), size_t(0));
}

TEST(help_keyboard_opens_a_window_that_b_closes) {
    Rig r;
    r.open("help", "help.keyboard");
    CHECK_EQ(r.stack().size(), size_t(1));
    r.keys("down,down");               // the list scrolls where the screen is small; nothing else happens
    CHECK_EQ(r.stack().size(), size_t(1));
    r.keys("b");
    CHECK_EQ(r.stack().size(), size_t(0));
}

}  // namespace
}  // namespace tt
