// Kiosk mode (docs/KIOSK.md), Settings -> System -> "Kiosk mode":
//   off: New PIN (the number pad, four digits) -A/Done-> the PIN again -A/Done-> on (a toast, the flow ends)
//                                                       \- different PINs: stays, says so      \- not saved: Failed -A-> the PIN again
//   on:  Turn off? -A-> off (a toast) | Failed -A-> Turn off?        B closes without a change
// The gate itself (Settings asking for the PIN) is in SettingsTab.

#include "app/settings/SystemService.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace {

using sysflow::Line;

enum { kNew = 0, kRepeat, kFailed, kOff, kOffFailed };

struct Flow {
    SystemService *svc = nullptr;
    std::string first;   // the PIN of the first entry, until the second one confirms it
};
using FlowPtr = std::shared_ptr<Flow>;

ui::Text key(const char *k) { return ui::Text::key(k); }
ui::Text title() { return key("settings.system.kiosk.title"); }

std::unique_ptr<ui::EntryPage> pinPage(const char *placeholder, const char *note) {
    ui::TextEntrySpec spec;
    spec.title = title();
    spec.placeholder = key(placeholder);
    spec.masked = true;
    spec.numeric = true;
    spec.maxLength = 4;
    spec.live = false;
    std::unique_ptr<ui::EntryPage> page(new ui::EntryPage(title(), spec));
    ui::EntryPage *raw = page.get();
    page->onEnter = [raw, note](ui::Wizard &) {
        raw->statusTone = ui::Tone::Neutral;
        raw->statusWord = ui::Text();
        raw->statusLine = key(note);
    };
    return page;
}

void addNewPage(WizardFlowPage &flow, const FlowPtr &f) {
    std::unique_ptr<ui::EntryPage> page = pinPage("settings.system.kiosk.placeholder", "settings.system.kiosk.new.note");
    page->validate = [](const std::string &typed) {
        return typed.size() == 4 ? ui::Text() : key("settings.system.kiosk.four");
    };
    page->onSubmit = [f](const std::string &typed, ui::Wizard &w) {
        f->first = typed;
        w.go(kRepeat);
    };
    page->backTo = ui::kClose;
    flow.add(kNew, std::move(page));
}

void addRepeatPage(WizardFlowPage &flow, const FlowPtr &f, WizardFlowPage *self) {
    std::unique_ptr<ui::EntryPage> page = pinPage("settings.system.kiosk.placeholder", "settings.system.kiosk.repeat.note");
    page->validate = [f](const std::string &typed) {
        if (typed.size() != 4) return key("settings.system.kiosk.four");
        return typed == f->first ? ui::Text() : key("settings.system.kiosk.differ");   // stays here, the keyboard keeps what was typed
    };
    page->onSubmit = [f, self](const std::string &typed, ui::Wizard &w) {
        if (f->svc->kioskEnable(typed)) {
            self->toast(key("settings.system.kiosk.nowOn"));
            w.close();
        } else {
            w.go(kFailed);
        }
    };
    page->backTo = kNew;
    flow.add(kRepeat, std::move(page));
}

void addFailedPage(WizardFlowPage &flow, const FlowPtr &) {
    flow.add(kFailed, sysflow::resultPage(title(), [](ui::WizardResult &r) {
        r.tone = ui::Tone::Error;
        r.headline = key("settings.system.kiosk.failed.headline");
        r.changed = key("settings.system.kiosk.failed.changed");
        r.next = key("settings.system.kiosk.failed.next");
        r.retry = kNew;
    }));
}

void addOffPage(WizardFlowPage &flow, const FlowPtr &f, WizardFlowPage *self) {
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, title()));
    page->onDraw = [](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        ui::WizardCentered c;
        c.icon = ui::IconId::Alert;
        c.headline = key("settings.system.kiosk.off.headline");
        c.lines = {key("settings.system.kiosk.off.body")};
        c.firstPrimary = true;
        ui::drawWizardCentered(p, t, body, c);
    };
    page->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "settings.system.kiosk.hint.turnOff", true), ui::hint(ui::HintKey::B, "hint.cancel", true)};
    };
    page->onEvent = [f, self](ui::WizardEvent e, ui::Wizard &w) {
        if (e != ui::WizardEvent::Confirm) return;
        if (f->svc->kioskDisable()) {
            self->toast(key("settings.system.kiosk.nowOff"));
            w.close();
        } else {
            w.go(kOffFailed);
        }
    };
    page->onBack = [] { return ui::kClose; };
    flow.add(kOff, std::move(page));
    flow.add(kOffFailed, sysflow::resultPage(title(), [](ui::WizardResult &r) {
        r.tone = ui::Tone::Error;
        r.headline = key("settings.system.kiosk.offfailed.headline");
        r.changed = key("settings.system.kiosk.offfailed.changed");
        r.next = key("settings.system.kiosk.offfailed.next");
        r.retry = kOff;
    }));
}

std::unique_ptr<WizardFlowPage> makeFlow(const FlowPtr &f) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    addNewPage(*flow, f);
    addRepeatPage(*flow, f, flow.get());
    addFailedPage(*flow, f);
    addOffPage(*flow, f, flow.get());
    return flow;
}

FlowPtr newFlow(SystemService &service) {
    FlowPtr f = std::make_shared<Flow>();
    f->svc = &service;
    return f;
}

}  // namespace

void openKioskFlow(SystemService &service, PageStack &pages) {
    FlowPtr f = newFlow(service);
    WizardFlowPage::launch(pages, makeFlow(f), service.kioskEnabled() ? kOff : kNew);
}

// For the host runner (see SystemFlows.h): "kiosk", "kiosk.repeat", "kiosk.failed", "kiosk.off", "kiosk.offfailed".
bool openKioskStep(SystemService &service, PageStack &pages, const std::string &step) {
    FlowPtr f = newFlow(service);
    ui::PageId first = kNew;
    if (step == "repeat") { f->first = "4821"; first = kRepeat; }
    else if (step == "failed") first = kFailed;
    else if (step == "off") first = kOff;
    else if (step == "offfailed") first = kOffFailed;
    else if (!step.empty()) return false;
    WizardFlowPage::launch(pages, makeFlow(f), first);
    return true;
}

void registerKioskStrings(ui::Catalog &c) {
    c.set("settings.system.kiosk.on", "On");
    c.set("settings.system.kiosk.off", "Off");
    c.set("settings.system.kiosk.title", "Kiosk mode");
    c.set("settings.system.kiosk.placeholder", "PIN");
    c.set("settings.system.kiosk.new.note", "Choose a 4-digit PIN. Settings will ask for it.");
    c.set("settings.system.kiosk.repeat.note", "Enter the same PIN again.");
    c.set("settings.system.kiosk.four", "A PIN has four digits.");
    c.set("settings.system.kiosk.differ", "The two PINs are not the same. Enter the PIN again, or go back.");
    c.set("settings.system.kiosk.nowOn", "Kiosk mode is on. Settings now ask for the PIN.");
    c.set("settings.system.kiosk.nowOff", "Kiosk mode is off.");
    c.set("settings.system.kiosk.failed.headline", "Could not turn on kiosk mode");
    c.set("settings.system.kiosk.failed.changed", "Nothing was changed. Settings are not locked.");
    c.set("settings.system.kiosk.failed.next", "Check that the card can be written to, then try again.");
    c.set("settings.system.kiosk.off.headline", "Turn off kiosk mode?");
    c.set("settings.system.kiosk.off.body", "Settings will open without a PIN again.");
    c.set("settings.system.kiosk.hint.turnOff", "Turn off");
    c.set("settings.system.kiosk.offfailed.headline", "Could not turn off kiosk mode");
    c.set("settings.system.kiosk.offfailed.changed", "Kiosk mode is still on.");
    c.set("settings.system.kiosk.offfailed.next", "Check that the card can be written to, then try again. The PIN file is kiosk.txt in the mister-pat folder.");
}

}  // namespace patsgui
