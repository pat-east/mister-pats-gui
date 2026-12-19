// The warning before Set up display and All settings: they change MiSTer.ini. It is asked every time, with A (go on) and B (cancel).
// Nothing is read or written here.

#include "app/settings/mister/MisterPages.h"

namespace patsgui {
namespace mister {

namespace {
ui::Text key(const char *k) { return ui::Text::key(k); }
}  // namespace

std::unique_ptr<ui::FnPage> makeWarningPage(std::function<void(ui::Wizard &)> onConfirm) {
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, key("settings.mister.warn.title")));
    page->onDraw = [](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        ui::WizardCentered c;
        c.icon = ui::IconId::Alert;
        c.tone = ui::Tone::Warning;
        c.headline = key("settings.mister.warn.headline");
        c.lines = {key("settings.mister.warn.body1"), key("settings.mister.warn.body2"), key("settings.mister.warn.body3"), key("settings.mister.warn.body4")};
        c.firstPrimary = true;
        ui::drawWizardCentered(p, t, body, c);
    };
    page->tone_ = ui::Tone::Warning;   // the orange frame and symbol of a warning
    page->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "hint.continue", true), ui::hint(ui::HintKey::B, "hint.cancel", true)};
    };
    page->onEvent = [onConfirm](ui::WizardEvent e, ui::Wizard &w) {
        if (e == ui::WizardEvent::Confirm) onConfirm(w);
    };
    page->onBack = [] { return ui::kClose; };
    return page;
}

void openWarningThen(PageStack &pages, std::function<std::unique_ptr<SettingsPage>()> next) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    WizardFlowPage *self = flow.get();
    flow->add(0, makeWarningPage([self, next](ui::Wizard &) { self->handOff(next()); }));
    WizardFlowPage::launch(pages, std::move(flow), 0);
}

void registerWarningStrings(ui::Catalog &c) {
    c.set("settings.mister.warn.title", "Before you go on");
    c.set("settings.mister.warn.headline", "These settings change MiSTer.ini");
    c.set("settings.mister.warn.body1", "A wrong value can leave the screen black until the old file is back.");
    c.set("settings.mister.warn.body2", "Nothing is written until you confirm it, and a backup of MiSTer.ini is made first.");
    c.set("settings.mister.warn.body3", "After saving the new options, your MiSTer will restart. You have to confirm within 30 seconds, otherwise a backup of the settings is restored and your MiSTer reboots again.");
    c.set("settings.mister.warn.body4", "If the changed settings break something, just don't press any button. The backup saves you from fixing your MiSTer.ini by hand.");
}

}  // namespace mister
}  // namespace patsgui
