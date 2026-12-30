// The library update (see Migration.h). Facts are rows, not sentences with numbers.

#include "app/Migration.h"

#include "ui-framework/kit/Text.h"
#include "ui-framework/kit/WizardParts.h"

namespace patsgui {
namespace {

constexpr ui::WizardFrame kFrame = ui::WizardFrame::Medium;

ui::Text flowTitle() { return ui::Text::key("migration.title"); }

std::vector<ui::KeyValueEntry> planRows(const MigrationPlan &plan) {
    auto row = [](const char *label, const std::string &value) {
        ui::KeyValueEntry e;
        e.label = ui::Text::key(label);
        e.value = ui::Text::data(value);
        return e;
    };
    // Four rows: on the 240 line screen there is no room for more.
    return {row("migration.row.games", ui::format("migration.row.games.value", {std::to_string(plan.games), std::to_string(plan.systems)})),
            row("migration.row.favorites", std::to_string(plan.favorites)), row("migration.row.recent", std::to_string(plan.recent)),
            row("migration.row.playlists", std::to_string(plan.playlists))};
}

void addOffer(WizardFlowPage &flow, MigrationService *service) {
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, flowTitle()));
    ui::FnPage *raw = page.get();
    std::shared_ptr<MigrationPlan> plan(new MigrationPlan);
    std::shared_ptr<ui::WizardResult> content(new ui::WizardResult);
    content->tone = ui::Tone::Neutral;
    content->status = ui::Text::key("migration.offer.word");
    content->headline = ui::Text::key("migration.offer.headline");
    content->next = ui::Text::key("migration.offer.next");
    raw->onEnter = [service, plan](ui::Wizard &) { *plan = service->plan(); };
    // The rows are made when drawn: the flow opens before the first frame, and a filled-in text needs the catalog of the running GUI.
    page->onDraw = [plan, content](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        content->rows = planRows(*plan);
        int first = 0;
        ui::drawWizardResult(p, t, body, *content, first);
    };
    page->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "hint.start", true), ui::hint(ui::HintKey::B, "hint.skip", true)};
    };
    page->onEvent = [service](ui::WizardEvent e, ui::Wizard &w) {
        if (e != ui::WizardEvent::Confirm && e != ui::WizardEvent::Start) return;
        service->start();
        w.go(kMigrationWorking);
    };
    page->onBack = [] { return ui::kClose; };
    flow.add(kMigrationOffer, std::move(page));
}

void addWorking(WizardFlowPage &flow, MigrationService *service) {
    std::unique_ptr<ui::BusyPage> page(new ui::BusyPage(flowTitle()));
    page->centered = true;
    page->cancelable = false;   // one short transaction: all or nothing
    page->status = ui::Text::key("migration.working");
    page->waitNote = ui::Text::key("migration.working.wait");
    ui::BusyPage *raw = page.get();
    page->onUpdate = [service, raw](float, ui::Wizard &w) {
        const MigrationService::State state = service->update();
        raw->fraction = service->progress();
        if (state == MigrationService::State::Running) return false;
        w.go(state == MigrationService::State::Done ? kMigrationDone : kMigrationFailed);
        return true;
    };
    flow.add(kMigrationWorking, std::move(page));
}

// "Try again" starts the job before the working page polls it.
class FailedPage : public ui::ResultPage {
public:
    explicit FailedPage(MigrationService *service) : ui::ResultPage(flowTitle()), service_(service) {
        ui::WizardResult r;
        r.tone = ui::Tone::Error;
        r.headline = ui::Text::key("migration.failed.headline");
        r.changed = ui::Text::key("migration.failed.changed");
        r.next = ui::Text::key("migration.failed.next");
        r.retry = kMigrationWorking;
        onEnter = [this, r](ui::Wizard &) { set(r); };
    }
    void handle(ui::WizardEvent event, ui::Wizard &w) override {
        if (event == ui::WizardEvent::Confirm) service_->start();
        ui::ResultPage::handle(event, w);
    }

private:
    MigrationService *service_;
};

void addResults(WizardFlowPage &flow, MigrationService *service) {
    std::unique_ptr<ui::ResultPage> done(new ui::ResultPage(flowTitle()));
    ui::ResultPage *raw = done.get();
    done->onEnter = [service, raw](ui::Wizard &) {
        ui::WizardResult r;
        r.headline = ui::Text::key("migration.done.headline");
        r.rows = planRows(service->plan());
        r.changed = ui::Text::key("migration.done.changed");
        raw->set(r);
    };
    flow.add(kMigrationDone, std::move(done));

    std::unique_ptr<FailedPage> failed(new FailedPage(service));
    flow.add(kMigrationFailed, std::move(failed));
}

}  // namespace

std::unique_ptr<WizardFlowPage> makeMigrationFlow(MigrationService &service) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(kFrame));
    addOffer(*flow, &service);
    addWorking(*flow, &service);
    addResults(*flow, &service);
    return flow;
}

void registerMigrationStrings(ui::Catalog &c) {
    c.set("migration.title", "Library update");
    c.set("migration.offer.word", "One time only");
    c.set("migration.offer.headline", "Move to the new database");
    c.set("migration.offer.next", "Old files and box art stay.");
    c.set("migration.row.games", "Games");
    c.set("migration.row.games.value", "{1} in {2} systems");
    c.set("migration.row.favorites", "Favorites");
    c.set("migration.row.recent", "Recent");
    c.set("migration.row.playlists", "Playlists");
    c.set("migration.working", "Moving your library");
    c.set("migration.working.wait", "This takes some time, hang on! Nothing is stuck or broken.");
    c.set("migration.done.headline", "Your library has moved");
    c.set("migration.done.changed", "Old files and box art unchanged.");
    c.set("migration.failed.headline", "The library could not be moved");
    c.set("migration.failed.changed", "Nothing was changed. Your library works as before.");
    c.set("migration.failed.next", "Try again, or close this and be asked at the next start.");
}

}  // namespace patsgui
