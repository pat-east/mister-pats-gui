// Keep or undo: after a restart with changes nobody has confirmed, the GUI asks "Is the picture good?" and counts 30 seconds. A keeps the
// changes. B, or no answer, puts the old MiSTer.ini back and restarts. The service counts (it knows the boot, not the frame rate) and the
// page only shows and acts; it works without any input, so a black screen cannot trap the user.

#include "app/settings/StandardPages.h"
#include "app/settings/mister/MisterPages.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace mister {
namespace {

enum { kKeep = 0, kFailed };

struct Flow {
    MisterService *svc = nullptr;
    MisterService::Check check;
    int shownSeconds = -1;
    bool undoing = false;
    std::string error;
};
using FlowPtr = std::shared_ptr<Flow>;

ui::Text key(const char *k) { return ui::Text::key(k); }

std::string changedNames(const std::vector<std::string> &keys) {
    std::string out;
    int n = 0;
    for (const std::string &k : keys) {
        if (n == 4) { out += ", ..."; break; }
        const Option *o = find(k);
        if (!out.empty()) out += ", ";
        out += o ? ui::Catalog::get().tr(textKey(*o, "name").c_str()) : k;
        ++n;
    }
    return out;
}

std::unique_ptr<WizardFlowPage> makeFlow(const FlowPtr &f) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Capture, key("settings.mister.keep.title")));
    page->tone_ = ui::Tone::Warning;
    page->onEnter = [f](ui::Wizard &) { f->check = f->svc->check(); f->shownSeconds = f->check.secondsLeft; f->undoing = false; };
    page->onUpdate = [f](float, ui::Wizard &w) {
        const MisterService::Check c = f->svc->check();
        f->check = c;
        if (!c.confirming) { w.close(); return true; }   // settled elsewhere
        if (c.secondsLeft <= 0 && !f->undoing) {
            f->undoing = true;
            if (f->svc->undo(f->error)) w.close();   // the MiSTer restarts with the old file
            else w.go(kFailed);
            return true;
        }
        if (c.secondsLeft == f->shownSeconds) return false;
        f->shownSeconds = c.secondsLeft;
        return true;
    };
    page->onDraw = [f](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        ui::WizardCentered c;
        c.icon = ui::IconId::Alert;
        c.tone = ui::Tone::Warning;
        c.headline = key("settings.mister.keep.headline");
        c.lines = {key("settings.mister.keep.body1"),
                   ui::Text::data(ui::format(f->check.secondsLeft == 1 ? "settings.mister.keep.second" : "settings.mister.keep.seconds", {std::to_string(f->check.secondsLeft)})),
                   ui::Text::data(ui::format("settings.mister.keep.changed", {changedNames(f->check.changedKeys)}))};
        c.firstPrimary = true;
        ui::drawWizardCentered(p, t, body, c);
    };
    page->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "settings.mister.keep.hint.keep", true), ui::hint(ui::HintKey::B, "settings.mister.keep.hint.undo", true)};
    };
    page->onEvent = [f](ui::WizardEvent e, ui::Wizard &w) {
        if (e == ui::WizardEvent::Confirm) {
            f->svc->keep();
            w.close();
        } else if (e == ui::WizardEvent::Back && !f->undoing) {
            f->undoing = true;
            if (f->svc->undo(f->error)) w.close();
            else w.go(kFailed);
        }
    };
    flow->add(kKeep, std::move(page));
    flow->add(kFailed, sysflow::resultPage(key("settings.mister.keep.title"), [f](ui::WizardResult &r) {
        r.tone = ui::Tone::Error;
        r.headline = key("settings.mister.keep.failed.headline");
        r.changed = key("settings.mister.keep.failed.changed");
        r.next = key("settings.mister.keep.failed.next");
        r.details = ui::Text::data(f->error);
    }));
    return flow;
}

}  // namespace

void openKeepFlow(MisterService &service, PageStack &pages) {
    FlowPtr f = std::make_shared<Flow>();
    f->svc = &service;
    WizardFlowPage::launch(pages, makeFlow(f), kKeep);
}

void openUndoneNotice(PageStack &pages) {
    ResultSpec spec;
    spec.kind = ResultSpec::Warning;
    spec.title = key("settings.mister.undone.title");
    spec.status = key("settings.mister.undone.status");
    spec.body = key("settings.mister.undone.body");
    pages.push(std::unique_ptr<SettingsPage>(new ResultPage(spec)));
}

void registerKeepStrings(ui::Catalog &c) {
    c.set("settings.mister.keep.title", "Keep settings");
    c.set("settings.mister.keep.headline", "Keep these settings?");
    c.set("settings.mister.keep.body1", "Is the picture good? Press A to keep the new settings.");
    c.set("settings.mister.keep.seconds", "{1} seconds left. Without an answer the old settings come back.");
    c.set("settings.mister.keep.second", "1 second left. Without an answer the old settings come back.");
    c.set("settings.mister.keep.changed", "Changed: {1}");
    c.set("settings.mister.keep.hint.keep", "Keep");
    c.set("settings.mister.keep.hint.undo", "Go back now");
    c.set("settings.mister.keep.failed.headline", "Could not put the old settings back");
    c.set("settings.mister.keep.failed.changed", "The new settings are still in MiSTer.ini.");
    c.set("settings.mister.keep.failed.next", "Open Settings, MiSTer, All settings and change them again, or restore the backup in mister-pat.");
    c.set("settings.mister.undone.title", "Settings undone");
    c.set("settings.mister.undone.status", "Restored");
    c.set("settings.mister.undone.body", "The new settings were not kept, so MiSTer.ini is back to how it was.");
}

}  // namespace mister
}  // namespace patsgui
