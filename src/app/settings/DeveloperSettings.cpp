#include "app/settings/DeveloperSettings.h"

#include "app/settings/StandardPages.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using namespace menu;


// The Classic rows of this category, in Classic's order (src/legacy/SettingsScreen.cpp buildRows() 639-643). Classic has two:
// "Wireframes" and "MiSTer Pats GUI (UI-Framework)". The second opens this very GUI from Classic, so inside the new GUI it
// does not exist (opening the GUI from itself would rebuild it under its own feet): not in the table, not in the service.
// Classic pushes the category unconditionally and both rows are always enabled; the same here (Cond::Always).
const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory developer{"developer", "Developer", Cond::Always, {}};
        developer.rows = {
            action("developer.wireframes", "Wireframes",
                   "Opens a demonstration of the new UI framework: a splash screen, the main-screen layout with tabs, system items and help, and example screens that show the framework's components. It is a development tool and changes nothing on the device. Back leaves it.",
                   "Classic: opens the framework demo (onOpenWireframes -> App::openWireframes)"),
            toggle("developer.sqlite", "Use SQLite database",
                   "Takes the game library from the SQLite database instead of the text files, from the next start on. The first time, the GUI asks to move the library over; each side then keeps its own changes.",
                   false),
            action("developer.deactivate", "Deactivate Developer Mode",
                   "Switches developer mode off. The Developer category disappears from Settings and the footer stops showing processor and memory use. The Konami code on the controller input test switches it on again.",
                   "New in the new GUI (no Classic counterpart)"),
        };
        developer.rows[0].show = Cond::FullDisplay;   // Wireframes is drawn for Full HD only
        return developer;
    }();
    return category;
}

void strings(ui::Catalog &c) {
    registerTable(c, table());
    c.set("settings.developer.deactivate.title", "Deactivate Developer Mode?");
    c.set("settings.developer.deactivate.body", "The Developer category and the figures in the footer will go away.");
    c.set("settings.developer.deactivate.confirm", "Deactivate");
}

}  // namespace

std::vector<VisibleRow> DeveloperSettings::rows(const MenuState &state) const { return visibleRows(table(), state); }

bool DeveloperSettings::shown(const MenuState &) const {
    const DeveloperService *s = service();
    return s && s->developerMode();
}

DeveloperService *DeveloperSettings::service() const {
    return attached() ? usable(env().services.developerService) : nullptr;
}

int DeveloperSettings::current(const std::string &id) const {
    const DeveloperService *s = service();
    if (s && id == "developer.sqlite") return s->useSqlite() ? 1 : 0;
    return kNoValue;
}

void DeveloperSettings::changed(const std::string &id, int value) {
    DeveloperService *s = service();
    if (s && id == "developer.sqlite") s->setUseSqlite(value != 0);
}

// A on "Wireframes": the host opens the framework demo as a takeover over the new GUI; B in the demo returns here.
// Handled (true) also without a service: the row then simply does nothing, it never falls through to the empty seam.
bool DeveloperSettings::activate(const std::string &rowId, PageStack &pages) {
    if (rowId == "developer.wireframes") {
        if (DeveloperService *s = service()) s->openWireframes();
        return true;
    }
    if (rowId == "developer.deactivate") {
        DeveloperService *s = service();
        if (!s) return true;
        ConfirmSpec spec;
        spec.title = ui::Text::key("settings.developer.deactivate.title");
        spec.body = ui::Text::key("settings.developer.deactivate.body");
        spec.confirmHint = ui::Text::key("settings.developer.deactivate.confirm");
        spec.onConfirm = [s](PageStack &) { s->disableDeveloperMode(); };
        pages.push(std::unique_ptr<SettingsPage>(new ConfirmPage(spec)));
        return true;
    }
    return false;
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(DeveloperSettings, strings);

}  // namespace patsgui
