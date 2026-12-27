// Developer mode (hidden): Settings -> Developer -> Deactivate Developer Mode asks first, then switches the mode off; the
// Developer category goes and the focus is back in the category list.

#include "app/PatsGui.h"
#include "app/SampleLibrary.h"
#include "app/SettingsTab.h"
#include "app/Strings.h"
#include "app/settings/SampleSettingsServices.h"
#include "app/tests/Test.h"
#include "ui-framework/kit/Text.h"

namespace tt {
namespace {

using namespace patsgui;

struct DevRig {
    SampleLibrary lib;
    SampleSettingsServices ss;
    Services services{lib};
    patsgui::State state;
    SettingsTab *settings = nullptr;
    DevRig() {
        static bool done = false;
        if (!done) { done = true; ui::registerFrameworkStrings(); registerStrings(); }
        ss.developer.developer = true;
        services.settings = &ss.services();
        state.tab = Tab::Settings;
        patsgui::attach(state, services);
        patsgui::update(state, 0.0f);
        settings = dynamic_cast<SettingsTab *>(state.views[size_t(Tab::Settings)].get());
    }
    void press(Event e) { patsgui::handle(state, e); patsgui::update(state, 0.1f); }
};

TEST(developer_mode_can_be_deactivated_after_a_confirmation) {
    DevRig r;
    CHECK(r.settings != nullptr);
    if (!r.settings) return;
    CHECK(r.settings->activateRowForTest("developer", "developer.deactivate"));
    CHECK(r.ss.developer.developer);   // the question comes first
    r.press(Event::Back);              // B: no
    CHECK(r.ss.developer.developer);
    CHECK(r.settings->activateRowForTest("developer", "developer.deactivate"));
    r.press(Event::Confirm);           // A: yes
    CHECK(!r.ss.developer.developer);
    r.press(Event::Left);              // the focus is not left on a category that is gone: nothing crashes, the list is drawn
    r.press(Event::Down);
}

TEST(developer_sqlite_switch_is_toggled_with_a) {
    DevRig r;
    CHECK(r.settings != nullptr);
    if (!r.settings) return;
    r.settings->focusCategoryForTest("developer");
    r.press(Event::Down);      // the second row, below Wireframes
    r.press(Event::Confirm);
    CHECK(r.ss.developer.sqlite);
    r.press(Event::Confirm);
    CHECK(!r.ss.developer.sqlite);
}

}  // namespace
}  // namespace tt
