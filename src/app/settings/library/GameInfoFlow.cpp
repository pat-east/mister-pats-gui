// Game info: facts about the games (developer, publisher, genre, year, players) from the libretro database and from LaunchBox,
// which adds the community rating, and from the user's own RomM server, which adds descriptions. One short flow of the same look as
// "Build game list": Sources (libretro and LaunchBox are checked; RomM is checked when it is set up, else muted) -> Working (a bar,
// B stops) -> Result (a row per source). The job itself runs behind LibraryService (GameInfoJob, a
// step per frame in the host's loop); these pages only read its state.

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

    {   // Sources: which databases to ask. Both are checked; A toggles a row, Start begins.
        struct SourcesData { ui::ChooseList list{ui::ChooseMode::Multiple}; };
        auto data = std::make_shared<SourcesData>();
        std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, ui::Text::key("settings.library.info.title")));
        page->continueKey_ = ui::HintKey::Start;
        page->onEnter = [svc, stopped, data](ui::Wizard &) {
            *stopped = false;
            std::vector<ui::ChooseItem> items;
            for (const char *source : {"libretro", "launchbox"}) {
                const bool libretro = std::string(source) == "libretro";
                ui::ChooseItem it;
                it.title = ui::Text::key(libretro ? "settings.library.info.source.libretro" : "settings.library.info.source.launchbox");
                it.detail = ui::Text::key(libretro ? "settings.library.info.source.libretro.detail" : "settings.library.info.source.launchbox.detail");
                it.checked = true;
                items.push_back(it);
            }
            {   // RomM: only when the server and a login are set up (Settings -> Game data -> RomM)
                const bool ready = svc->romm().configured;
                ui::ChooseItem it;
                it.title = ui::Text::key("settings.library.info.source.romm");
                it.detail = ui::Text::key(ready ? "settings.library.info.source.romm.detail" : "settings.library.info.source.romm.setup");
                it.checked = ready;
                it.disabled = !ready;
                items.push_back(it);
            }
            data->list.setItems(items);
            data->list.setCursor(0);
        };
        page->onCanContinue = [data](ui::Text &reason) {
            if (data->list.checkedCount() > 0) return true;
            reason = ui::Text::key("settings.library.info.none");
            return false;
        };
        page->onDraw = [svc, data](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
            drawQuestionList(p, t, body,
                             ui::Text::key(svc->gameInfoPresent() ? "settings.library.info.question.update" : "settings.library.info.question"),
                             ui::Text::key("settings.library.info.question.line"), data->list, 0);
        };
        page->onHints = [] {
            return std::vector<ui::Hint>{ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::A, "settings.library.info.toggle", false),
                                         ui::hint(ui::HintKey::Start, "hint.start", true)};
        };
        page->onEvent = [svc, data](ui::WizardEvent e, ui::Wizard &w) {
            if (e != ui::WizardEvent::Start) { data->list.handle(e); return; }
            unsigned sources = 0;
            for (int row : data->list.checked())
                sources |= row == 0 ? unsigned(kGameInfoLibretro) : row == 1 ? unsigned(kGameInfoLaunchBox) : unsigned(kGameInfoRomm);
            if (sources == 0) return;
            svc->startGameInfo(sources);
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
                // A row per chosen source; a source that failed says so while the other one's result stands.
                auto row = [&r](const char *label, const GameInfoSourceResult &src) {
                    if (!src.selected && src.error.empty()) return;
                    ui::KeyValueEntry e;
                    e.label = ui::Text::key(label);
                    e.hasStatus = true;
                    if (src.ok) {
                        e.tone = ui::Tone::Done;
                        e.value = ui::Text::data(ui::plural("settings.library.info.row.systems", long(src.systems)));
                    } else {
                        e.tone = ui::Tone::Error;
                        e.value = ui::Text::key("settings.library.info.row.failed");
                    }
                    r.rows.push_back(e);
                };
                row("settings.library.info.source.libretro", g.libretro);
                row("settings.library.info.source.launchbox", g.launchBox);
                if (g.launchBox.ok) {
                    ui::KeyValueEntry e;
                    e.label = ui::Text::key("settings.library.info.row.rated");
                    e.value = ui::Text::data(ui::plural("settings.library.info.row.games", long(g.launchBox.rated)));
                    r.rows.push_back(e);
                }
                row("settings.library.info.source.romm", g.romm);
                if (g.romm.ok) {
                    ui::KeyValueEntry e;
                    e.label = ui::Text::key("settings.library.info.row.rommGames");
                    e.value = ui::Text::data(ui::plural("settings.library.info.row.games", long(g.romm.games)));
                    r.rows.push_back(e);
                }
                std::string why;
                for (const GameInfoSourceResult *src : {&g.libretro, &g.launchBox, &g.romm})
                    if (!src->error.empty() && (!src->ok || src == &g.romm)) why += (why.empty() ? "" : "\n") + src->error;
                if (!why.empty()) {
                    r.tone = ui::Tone::Warning;
                    r.details = ui::Text::data(why);
                }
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
    if (which >= 1 && svc->gameInfo().state == GameInfoProgress::State::Idle) svc->startGameInfo(kGameInfoLibretro | kGameInfoLaunchBox);
    WizardFlowPage::launch(pages, makeGameInfoFlow(svc, std::make_shared<bool>(false)), which == 0 ? kStart : which == 1 ? kWork : kDone);
}
}  // namespace detail

void registerGameInfoStrings(ui::Catalog &c) {
    c.set("settings.library.info.title", "Game info");
    c.set("settings.library.info.question", "Where should the game info come from?");
    c.set("settings.library.info.question.update", "Update the game info from");
    c.set("settings.library.info.question.line", "Needs an Internet connection. Your games are not changed.");
    c.set("settings.library.info.source.libretro", "Libretro");
    c.set("settings.library.info.source.libretro.detail", "Developer, publisher, genre, year and players. About a minute.");
    c.set("settings.library.info.source.launchbox", "LaunchBox");
    c.set("settings.library.info.source.launchbox.detail", "The same facts and the community rating. Loads about 110 MB, takes a few minutes.");
    c.set("settings.library.info.source.romm", "RomM");
    c.set("settings.library.info.source.romm.detail", "Your own server: facts, descriptions and ratings, matched by file name.");
    c.set("settings.library.info.source.romm.setup", "Set up your server first: Settings, Game data, RomM.");
    c.set("settings.library.info.row.rommGames", "Found on RomM");
    c.set("settings.library.info.toggle", "Select");
    c.set("settings.library.info.none", "Choose at least one source.");
    c.set("settings.library.info.working", "Getting game information");
    c.set("settings.library.info.stopping", "Stopping");
    c.set("settings.library.info.wait", "Libretro goes system by system. LaunchBox is one big download. RomM is read platform by platform. Systems a source does not cover are skipped.");
    c.set("settings.library.info.done", "Game information ready");
    c.set("settings.library.info.row.systems.one", "{1} system");
    c.set("settings.library.info.row.systems.other", "{1} systems");
    c.set("settings.library.info.row.failed", "Failed");
    c.set("settings.library.info.row.rated", "Rated");
    c.set("settings.library.info.row.games.one", "{1} game");
    c.set("settings.library.info.row.games.other", "{1} games");
    c.set("settings.library.info.stopped", "Stopped");
    c.set("settings.library.info.stopped.changed", "What was saved so far is kept.");
    c.set("settings.library.info.stopped.next", "Start it again to get the rest.");
    c.set("settings.library.info.failed", "Could not get game information");
    c.set("settings.library.info.failed.changed", "Nothing was saved.");
    c.set("settings.library.info.failed.next", "Check the Internet connection, then try again.");
}

}  // namespace library
}  // namespace patsgui
