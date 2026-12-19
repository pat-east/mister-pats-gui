// Review and save: the check (every change as old -> new), the save, and "Restart now?". The last pages of the display wizard and the
// flow behind the row "Review and save". A save writes MiSTer.ini (backup first) and arms the 30-second check for the next start.

#include "app/settings/mister/MisterPages.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace mister {
namespace {

enum { kReview = kReviewFirst, kSaved, kSaveFailed, kRestartFailed };

struct Flow {
    StatePtr state;
    ui::ChooseList list{ui::ChooseMode::Single};
    std::string error;
};
using FlowPtr = std::shared_ptr<Flow>;

ui::Text key(const char *k) { return ui::Text::key(k); }
ui::Text title() { return key("settings.mister.review.title"); }

void fillReview(Flow &f) {
    std::vector<ui::ChooseItem> items;
    for (const SettingChange &c : f.state->changes()) {
        const Option *o = find(c.key);
        std::string from, to;
        std::string old;
        const bool had = f.state->inFileOf(c.section, c.key, old);
        if (o) {
            from = f.state->valueTextFor(*o, had, old);
            to = f.state->valueTextFor(*o, !c.unset, c.value);
        } else {
            from = had ? old : ui::Catalog::get().tr("settings.mister.value.notset");
            to = c.unset ? ui::Catalog::get().tr("settings.mister.value.notset") : c.value;
        }
        ui::ChooseItem item;
        const std::string name = o ? ui::Catalog::get().tr(textKey(*o, "name").c_str()) : c.key;
        item.title = c.section.empty() ? (o ? ui::Text::key(textKey(*o, "name").c_str()) : ui::Text::data(c.key))
                                       : ui::Text::data(ui::format("settings.mister.review.incore", {name, sectionLabel(c.section)}));   // "Scaling (SNES)"
        item.detail = ui::Text::data(from + "  →  " + to);
        if (o && o->risky) { item.status = key("settings.mister.review.risky"); item.statusTone = ui::Tone::Warning; }
        items.push_back(item);
    }
    f.list.setItems(items);
}

}  // namespace

void addSavePages(WizardFlowPage &flow, const StatePtr &state) {
    FlowPtr f = std::make_shared<Flow>();
    f->state = state;
    WizardFlowPage *self = &flow;

    // ---- Review
    std::unique_ptr<ui::FnPage> review(new ui::FnPage(ui::WizardPage::Kind::Step, title()));
    review->onEnter = [f](ui::Wizard &) { fillReview(*f); };
    review->onDraw = [f](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        if (f->list.items().empty()) {
            ui::WizardCentered c;
            c.icon = ui::IconId::Check;
            c.headline = key("settings.mister.review.none.headline");
            c.lines = {key("settings.mister.review.none.body")};
            ui::drawWizardCentered(p, t, body, c);
            return;
        }
        sysflow::Line note;
        note.text = key("settings.mister.review.note");
        sysflow::drawHeadlineChoose(p, t, body, key("settings.mister.review.headline"), f->list, note);
    };
    review->onHints = [f] {
        std::vector<ui::Hint> h;
        if (f->list.items().empty()) { h.push_back(ui::hint(ui::HintKey::A, "hint.done", true)); return h; }
        h.push_back(ui::hint(ui::HintKey::UpDown, "hint.move"));
        h.push_back(ui::hint(ui::HintKey::A, "settings.mister.hint.save", true));
        h.push_back(ui::hint(ui::HintKey::Y, "settings.mister.hint.undoone", true));
        h.push_back(ui::hint(ui::HintKey::X, "settings.mister.hint.undoall", true));
        return h;
    };
    review->onEvent = [f, self](ui::WizardEvent e, ui::Wizard &w) {
        if (f->list.items().empty()) { if (e == ui::WizardEvent::Confirm) w.close(); return; }
        if (e == ui::WizardEvent::X) { f->state->clear(); fillReview(*f); w.close(); return; }
        if (e == ui::WizardEvent::Y) {
            const std::vector<SettingChange> now = f->state->changes();
            const int at = f->list.cursor();
            if (at >= 0 && at < int(now.size())) f->state->unstage(now[size_t(at)].section, now[size_t(at)].key);
            fillReview(*f);
            if (f->list.items().empty()) w.close();
            return;
        }
        if (f->list.handle(e) != ui::ChooseOutcome::Chosen) return;
        std::string error;
        if (f->state->service().save(f->state->changes(), error)) {
            f->state->clear();
            std::string ignore;
            f->state->reload(ignore);
            self->toast(key("settings.mister.saved.toast"));
            w.go(kSaved);
        } else {
            f->error = error;
            w.go(kSaveFailed);
        }
    };
    flow.add(kReview, std::move(review));

    // ---- Saved: restart now or later
    std::unique_ptr<ui::FnPage> saved(new ui::FnPage(ui::WizardPage::Kind::Step, key("settings.mister.saved.title")));
    saved->onDraw = [](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        ui::WizardCentered c;
        c.icon = ui::IconId::Check;
        c.headline = key("settings.mister.saved.headline");
        c.lines = {key("settings.mister.saved.body1"), key("settings.mister.saved.body2"), key("settings.mister.saved.body3")};
        c.firstPrimary = true;
        ui::drawWizardCentered(p, t, body, c);
    };
    saved->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "settings.mister.hint.restart", true), ui::hint(ui::HintKey::B, "settings.mister.hint.later", true)};
    };
    saved->onBack = [] { return ui::kClose; };
    saved->onEvent = [f](ui::WizardEvent e, ui::Wizard &w) {
        if (e != ui::WizardEvent::Confirm) return;
        if (f->state->service().restart(f->error)) w.close();   // the system goes down
        else w.go(kRestartFailed);
    };
    flow.add(kSaved, std::move(saved));

    flow.add(kSaveFailed, sysflow::resultPage(title(), [f](ui::WizardResult &r) {
        r.tone = ui::Tone::Error;
        r.headline = key("settings.mister.savefailed.headline");
        r.changed = key("settings.mister.savefailed.changed");
        r.next = key("settings.mister.savefailed.next");
        r.details = ui::Text::data(f->error);
        r.retry = kReview;
    }));
    flow.add(kRestartFailed, sysflow::resultPage(title(), [f](ui::WizardResult &r) {
        r.tone = ui::Tone::Error;
        r.headline = key("settings.mister.restartfailed.headline");
        r.changed = key("settings.mister.restartfailed.changed");
        r.next = key("settings.mister.restartfailed.next");
        r.details = ui::Text::data(f->error);
        r.retry = kSaved;
    }));
}

void openReviewFlow(const StatePtr &state, PageStack &pages) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    addSavePages(*flow, state);
    WizardFlowPage::launch(pages, std::move(flow), kReview);
}

}  // namespace mister
}  // namespace patsgui
