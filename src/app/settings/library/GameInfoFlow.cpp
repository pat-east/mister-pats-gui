// Game info: facts about the games (developer, publisher, genre, year, players) from the libretro database. One short flow of
// the same look as "Build game list": Start (what happens) -> Working (a bar, B stops) -> Result. The job itself runs behind
// LibraryService (GameInfoJob, one field of one system per frame in the host's loop); these pages only read its state.

#include <memory>

#include "app/settings/library/FlowShared.h"
#include "app/settings/library/LibraryPages.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

enum { kStart = 0, kWork = 1, kDone = 2 };

bool running(const GameInfoProgress &g) { return g.state == GameInfoProgress::State::Working; }

std::unique_ptr<WizardFlowPage> makeGameInfoFlow(LibraryService *svc, std::shared_ptr<bool> stopped) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(kLibraryFlowFrame));

    {   // Start
        std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, ui::Text::key("settings.library.info.title")));
        page->onEnter = [stopped](ui::Wizard &) { *stopped = false; };
        page->onDraw = [svc](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
            ui::WizardCentered c;
            c.icon = ui::IconId::Search;
            c.headline = ui::Text::key(svc->gameInfoPresent() ? "settings.library.info.headline.update" : "settings.library.info.headline");
            c.lines = {ui::Text::key("settings.library.info.p1"), ui::Text::key("settings.library.info.p2")};
            ui::drawWizardCentered(p, t, body, c);
        };
        page->onHints = [] { return std::vector<ui::Hint>{ui::hint(ui::HintKey::A, "hint.start", true)}; };
        page->onEvent = [svc](ui::WizardEvent e, ui::Wizard &w) {
            if (e != ui::WizardEvent::Confirm && e != ui::WizardEvent::Start) return;
            svc->startGameInfo();
            w.go(kWork);
        };
        flow->add(kStart, std::move(page));
    }

    {   // Working
        std::unique_ptr<ui::BusyPage> page(new ui::BusyPage(ui::Text::key("settings.library.info.title")));
        page->centered = true;
        ui::BusyPage *raw = page.get();
        auto stopping = std::make_shared<bool>(false);
        auto fill = [svc, raw, stopping]() {
            const GameInfoProgress g = svc->gameInfo();
            raw->status = ui::Text::key(*stopping ? "settings.library.info.stopping" : "settings.library.info.working");
            raw->waitNote = ui::Text::key("settings.library.info.wait");
            raw->fraction = g.progress;
            if (*stopping) { raw->detail = ui::Text(); raw->facts = ui::Text(); return; }
            raw->setDetail(g.statusLine.empty() ? ui::Text() : ui::Text::data(g.statusLine), ui::Text());
        };
        page->onEnter = [fill, raw, stopping](ui::Wizard &) {
            *stopping = false;
            raw->cancelable = true;
            raw->detail = ui::Text();
            raw->facts = ui::Text();
            fill();
        };
        page->onUpdate = [svc, fill](float, ui::Wizard &w) {
            const GameInfoProgress g = svc->gameInfo();
            if (g.state == GameInfoProgress::State::Done || g.state == GameInfoProgress::State::Failed) { w.go(kDone); return true; }
            fill();
            return true;
        };
        // Stopping is harmless: what was saved stays, and the next run fills the rest.
        page->onCancel = [svc, stopped, raw, stopping](ui::Wizard &w) {
            if (running(svc->gameInfo())) *stopped = true;
            svc->cancelGameInfo();
            if (running(svc->gameInfo())) { *stopping = true; raw->cancelable = false; }
            else w.go(kDone);
        };
        page->onLeave = [svc](bool) { if (running(svc->gameInfo())) svc->cancelGameInfo(); };
        flow->add(kWork, std::move(page));
    }

    {   // Result
        std::unique_ptr<ui::ResultPage> page(new ui::ResultPage(ui::Text::key("settings.library.info.title")));
        ui::ResultPage *raw = page.get();
        page->onEnter = [svc, stopped, raw](ui::Wizard &) {
            const GameInfoProgress g = svc->gameInfo();
            ui::WizardResult r;
            if (g.state == GameInfoProgress::State::Done) {
                r.tone = ui::Tone::Done;
                r.headline = ui::Text::key("settings.library.info.done");
                r.changed = ui::Text::data(ui::plural("settings.library.info.done.systems", long(g.updated)));
                r.next = ui::Text::key("settings.library.info.done.next");
            } else if (*stopped) {
                r.tone = ui::Tone::Warning;
                r.status = ui::Text::key("settings.library.done.stopped.word");
                r.headline = ui::Text::key("settings.library.info.stopped");
                r.changed = ui::Text::key("settings.library.info.stopped.changed");
                r.next = ui::Text::key("settings.library.info.stopped.next");
            } else {
                r.tone = ui::Tone::Error;
                r.headline = ui::Text::key("settings.library.info.failed");
                r.changed = ui::Text::key("settings.library.info.failed.changed");
                r.next = ui::Text::key("settings.library.info.failed.next");
                r.details = ui::Text::data(g.error);
                r.retry = kStart;
            }
            raw->set(r);
        };
        flow->add(kDone, std::move(page));
    }
    return flow;
}

}  // namespace

void openGameInfo(LibraryService &svc, PageStack &pages) {
    WizardFlowPage::launch(pages, makeGameInfoFlow(&svc, std::make_shared<bool>(false)), kStart);
}

namespace detail {
// For the host runner: 0 Start, 1 Working, 2 Result.
void openGameInfoAt(LibraryService *svc, PageStack &pages, int which) {
    if (which >= 1 && svc->gameInfo().state == GameInfoProgress::State::Idle) svc->startGameInfo();
    WizardFlowPage::launch(pages, makeGameInfoFlow(svc, std::make_shared<bool>(false)), which == 0 ? kStart : which == 1 ? kWork : kDone);
}
}  // namespace detail

void registerGameInfoStrings(ui::Catalog &c) {
    c.set("settings.library.info.title", "Game info");
    c.set("settings.library.info.headline", "Get game information");
    c.set("settings.library.info.headline.update", "Update game information");
    c.set("settings.library.info.p1", "Downloads developer, publisher, genre, year and players for your games from the libretro database. No account is needed.");
    c.set("settings.library.info.p2", "Needs an Internet connection. It takes a minute or two and does not change your games.");
    c.set("settings.library.info.working", "Downloading game information");
    c.set("settings.library.info.stopping", "Stopping the download");
    c.set("settings.library.info.wait", "One system after the other. Systems the database does not cover, such as discs, are skipped.");
    c.set("settings.library.info.done", "Game information ready");
    c.set("settings.library.info.done.systems.one", "Saved for {1} system.");
    c.set("settings.library.info.done.systems.other", "Saved for {1} systems.");
    c.set("settings.library.info.done.next", "The list view shows it next to the game, and the Games tab can filter by it.");
    c.set("settings.library.info.stopped", "Download stopped");
    c.set("settings.library.info.stopped.changed", "What was saved so far is kept.");
    c.set("settings.library.info.stopped.next", "Start it again to get the rest.");
    c.set("settings.library.info.failed", "Could not get game information");
    c.set("settings.library.info.failed.changed", "Nothing was saved.");
    c.set("settings.library.info.failed.next", "Check the Internet connection, then try again.");
}

}  // namespace library
}  // namespace patsgui
