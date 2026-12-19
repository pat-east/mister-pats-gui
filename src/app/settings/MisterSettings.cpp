#include "app/settings/MisterSettings.h"

#include "app/settings/StandardPages.h"

namespace patsgui {
namespace {

void strings(ui::Catalog &c) { mister::registerMisterPageStrings(c); }

}  // namespace

void MisterSettings::registerStrings(ui::Catalog &c) { strings(c); }

MisterService *MisterSettings::service() const { return attached() ? usable(env().services.misterService) : nullptr; }

mister::StatePtr MisterSettings::prepare(PageStack &pages) {
    MisterService *s = service();
    if (!s) return nullptr;
    if (!state_) state_ = std::make_shared<mister::State>(*s);
    std::string error;
    if (!state_->reload(error)) {
        ResultSpec spec;
        spec.kind = ResultSpec::Error;
        spec.title = ui::Text::key("settings.mister.readfailed.title");
        spec.body = ui::Text::key("settings.mister.readfailed.body");
        spec.whatToDo = ui::Text::key("settings.mister.readfailed.next");
        spec.details = ui::Text::data(error);
        pages.push(std::unique_ptr<SettingsPage>(new ResultPage(spec)));
        return nullptr;
    }
    return state_;
}

bool MisterSettings::activate(const std::string &rowId, PageStack &pages) {
    if (rowId != "mister.display" && rowId != "mister.all" && rowId != "mister.review") return false;
    if (mister::StatePtr state = prepare(pages)) {
        if (rowId == "mister.display") mister::openDisplayWizard(state, pages);
        else if (rowId == "mister.all") mister::openAllSettings(state, pages);
        else mister::openReviewFlow(state, pages);
    }
    return true;   // handled also without a service: the row then does nothing
}

bool MisterSettings::openPage(const std::string &pageId, PageStack &pages) {
    MisterService *s = service();
    if (pageId == "keep" && s) { mister::openKeepFlow(*s, pages); return true; }
    if (pageId == "undone") { mister::openUndoneNotice(pages); return true; }
    if (pageId == "display") return activate("mister.display", pages);
    if (pageId == "all") return activate("mister.all", pages);
    if (pageId == "review") return activate("mister.review", pages);
    return false;
}

void MisterSettings::onShow() {
    // Settings was opened: the counts next to the rows come from MiSTer.ini as it is now (one small read).
    MisterService *s = service();
    if (!s) return;
    if (!state_) state_ = std::make_shared<mister::State>(*s);
    std::string ignore;
    state_->reload(ignore);
    shownOffered_ = -1;
}

// Once per GUI start: is an unconfirmed change waiting (30 seconds), or was one just undone? Never polled again.
void MisterSettings::pollCheck() {
    if (checkPolled_) return;
    MisterService *s = service();
    if (!s) return;
    checkPolled_ = true;
    pendingKeep_ = s->check().confirming;
    pendingNotice_ = s->takeUndoneNotice();
}

bool MisterSettings::background(float) {
    pollCheck();
    return false;
}

bool MisterSettings::wantsAttention() const {
    const_cast<MisterSettings *>(this)->pollCheck();
    return pendingKeep_ || pendingNotice_;
}

bool MisterSettings::update(float) {
    pollCheck();
    bool redraw = false;
    MisterService *s = service();
    if (s && pendingKeep_) {
        pendingKeep_ = false;
        mister::openKeepFlow(*s, env().pages);
        redraw = true;
    } else if (pendingNotice_) {
        pendingNotice_ = false;
        mister::openUndoneNotice(env().pages);
        redraw = true;
    }
    if (state_) {
        const size_t changes = state_->changeCount();
        const int offered = state_->offeredCount();
        if (changes != shownChanges_ || offered != shownOffered_) {
            shownChanges_ = changes;
            shownOffered_ = offered;
                        env().state.status["system.mister.review"] = std::to_string(changes) + (changes == 1 ? " change" : " changes");
            redraw = true;
        }
    }
    return redraw;
}

}  // namespace patsgui
