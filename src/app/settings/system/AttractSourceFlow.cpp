// Attract source: one list page, opened from Settings -> System -> "Attract source" (shown while the screensaver style is the attract mode).
// All games, Favorites, Recently played, then the systems that have games. A saves and closes with a toast; B closes without a change.
// The choice is stored as "all", "favorites", "recent" or "system:<NAME>" (Preferences::attractSource).

#include "app/settings/SystemService.h"
#include "app/SystemNames.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace {

using sysflow::Line;

struct Flow {
    SystemService *svc = nullptr;
    std::vector<std::string> sources;   // the stored value of each list row
    ui::ChooseList list{ui::ChooseMode::Single};
};
using FlowPtr = std::shared_ptr<Flow>;

ui::Text key(const char *k) { return ui::Text::key(k); }

std::string labelOf(const Flow &f, const std::string &source) { return attractSourceLabel(source, f.svc); }

void fill(Flow &f) {
    f.sources = {"all", "favorites", "recent"};
    for (const SystemService::AttractPlaylist &p : f.svc->attractPlaylists()) f.sources.push_back("playlist:" + p.id);
    for (const std::string &name : f.svc->attractSystems()) f.sources.push_back("system:" + name);
    const std::string now = f.svc->attractSource();
    std::vector<ui::ChooseItem> items;
    int current = 0;
    for (size_t i = 0; i < f.sources.size(); ++i) {
        ui::ChooseItem item;
        item.title = ui::Text::data(labelOf(f, f.sources[i]));
        items.push_back(item);
        if (f.sources[i] == now) current = int(i);
    }
    f.list.setItems(items);
    f.list.setCursor(current);
    f.list.setCurrent(current);   // the one in use is marked and the cursor starts there
}

std::unique_ptr<WizardFlowPage> makeFlow(const FlowPtr &f) {
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    WizardFlowPage *self = flow.get();
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, key("settings.system.attract.title")));
    f->list.setJumpByLetter(true);
    page->onEnter = [f](ui::Wizard &) { fill(*f); };
    page->onDraw = [f](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        Line note;   // one line, only while the cursor is on a playlist
        const int at = f->list.cursor();
        if (at >= 0 && at < int(f->sources.size()) && f->sources[size_t(at)].compare(0, 9, "playlist:") == 0) note.text = key("settings.system.attract.note");
        sysflow::drawHeadlineChoose(p, t, body, key("settings.system.attract.headline"), f->list, note);
    };
    page->onHints = [f] {
        std::vector<ui::Hint> h{ui::hint(ui::HintKey::UpDown, "hint.move")};
        if (f->list.items().size() > 12) h.push_back(ui::hint(ui::HintKey::Triggers, "hint.jump"));
        h.push_back(ui::hint(ui::HintKey::A, "hint.choose", true));
        return h;
    };
    page->onEvent = [f, self](ui::WizardEvent e, ui::Wizard &w) {
        if (f->list.handle(e) != ui::ChooseOutcome::Chosen) return;
        const int at = f->list.cursor();
        if (at < 0 || at >= int(f->sources.size())) return;
        f->svc->setAttractSource(f->sources[size_t(at)]);
        self->toast(ui::Text::data(ui::format("settings.system.attract.set", {labelOf(*f, f->sources[size_t(at)])})));
        w.close();
    };
    flow->add(0, std::move(page));
    return flow;
}

}  // namespace

std::string attractSourceLabel(const std::string &source, const SystemService *service) {
    ui::Catalog &c = ui::Catalog::get();
    if (source.compare(0, 9, "playlist:") == 0) {
        // A deleted playlist plays All games (the empty-source rule); the setting itself is not rewritten.
        if (service)
            for (const SystemService::AttractPlaylist &p : service->attractPlaylists())
                if ("playlist:" + p.id == source) return ui::format("settings.system.attract.src.playlist", {p.name});
        return c.tr("settings.system.attract.src.all");
    }
    if (source == "favorites") return c.tr("settings.system.attract.src.favorites");
    if (source == "recent") return c.tr("settings.system.attract.src.recent");
    if (source.compare(0, 7, "system:") == 0 && source.size() > 7) return getSystemName(source.substr(7));
    return c.tr("settings.system.attract.src.all");
}

void openAttractSourceFlow(SystemService &service, PageStack &pages) {
    FlowPtr f = std::make_shared<Flow>();
    f->svc = &service;
    WizardFlowPage::launch(pages, makeFlow(f), 0);
}

bool openAttractSourceStep(SystemService &service, PageStack &pages, const std::string &step) {
    if (!step.empty()) return false;
    openAttractSourceFlow(service, pages);
    return true;
}

void registerAttractSourceStrings(ui::Catalog &c) {
    c.set("settings.system.attract.title", "Attract source");
    c.set("settings.system.attract.headline", "Which games should the attract mode start?");
    c.set("settings.system.attract.src.all", "All games");
    c.set("settings.system.attract.src.favorites", "Favorites");
    c.set("settings.system.attract.src.recent", "Recently played");
    c.set("settings.system.attract.src.playlist", "Playlist: {1}");
    c.set("settings.system.attract.note", "Games of systems the attract mode cannot play (computers, discs) are skipped.");
    c.set("settings.system.attract.set", "Attract mode will use: {1}");
}

}  // namespace patsgui
