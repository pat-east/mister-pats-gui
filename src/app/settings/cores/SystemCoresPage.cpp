// Settings -> Cores -> System to core association. A table of the systems that have games (never Arcade: every arcade game names its own
// core), sorted by name: the system, the core it plays with, and that core's version (the date of its newest build). A system without a core
// says "not associated". A opens the cores that are installed; the one chosen is kept and used from then on. The first entry, Automatic,
// goes back to the core the GUI finds by itself.

#include <algorithm>
#include <memory>

#include "app/settings/StandardPages.h"
#include "app/SystemNames.h"
#include "app/settings/cores/SystemCoresPage.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/List.h"

namespace patsgui {
namespace cores {
namespace {

std::string tr(const char *k) { return ui::Catalog::get().tr(k); }

class SystemCoresPage : public SettingsPage {
public:
    explicit SystemCoresPage(Library &library) : library_(library), changes_(std::make_shared<int>(0)) { reload(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        if (seen_ == *changes_) return false;
        reload();   // a core was chosen on the page above this one
        return true;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        const ui::Text info = rows_.empty() ? ui::Text()
                                            : ui::Text::data(ui::format(rows_.size() == 1 ? "settings.cores.assoc.count.one" : "settings.cores.assoc.count.other",
                                                                        {std::to_string(rows_.size())}));
        const ui::Rect body = drawSettingsPageFrame(p, t, content, ui::Text::key("settings.cores.assoc.title"), info);
        if (rows_.empty()) {
            ui::EmptyPageSpec spec;
            spec.title = ui::Text::key("settings.cores.assoc.empty");
            spec.why = ui::Text::key("settings.cores.assoc.empty.why");
            ui::drawEmptyPage(p, t, body, spec);
            return;
        }

        std::vector<ui::TableRow> table;
        for (const SystemCore &row : rows_) {
            ui::TableCell system, core, version;
            system.text = row.name;
            system.bold = row.chosen;
            core.text = row.core.empty() ? tr("settings.cores.assoc.none") : row.core;
            core.dim = row.core.empty();
            core.bold = row.chosen;
            version.text = row.version;
            version.dim = true;
            if (t.compact()) {   // the compact display has no room for a column of its own: the version follows the core
                if (!row.version.empty()) core.text += "  " + row.version;
                table.push_back({system, core});
            } else {
                table.push_back({system, core, version});
            }
        }
        auto col = [](const char *k, int w) { ui::TableColumn c; c.header = ui::Text::key(k); c.weight = w; return c; };
        std::vector<ui::TableColumn> cols;
        if (t.compact()) cols = {col("settings.cores.assoc.system", 45), col("settings.cores.assoc.core", 55)};
        else cols = {col("settings.cores.assoc.system", 40), col("settings.cores.assoc.core", 40), col("settings.cores.assoc.version", 20)};

        cursor_ = std::max(0, std::min(cursor_, int(rows_.size()) - 1));
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
        fit_ = std::max(1, ui::drawTable(p, t, body, cols, table, cursor_, first_));
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(rows_.size());
        switch (event) {
            case Event::Up: cursor_ = ui::ListLayout::move(cursor_, count, -1); return true;
            case Event::Down: cursor_ = ui::ListLayout::move(cursor_, count, 1); return true;
            case Event::Left: cursor_ = ui::ListLayout::move(cursor_, count, -std::max(1, fit_ - 1)); return true;   // a page: the visible rows
            case Event::Right: cursor_ = ui::ListLayout::move(cursor_, count, std::max(1, fit_ - 1)); return true;
            case Event::Confirm:
                if (cursor_ >= 0 && cursor_ < count) openChoices(rows_[size_t(cursor_)], stack);
                return true;
            case Event::Back: stack.pop(); return true;
            default: return true;   // nothing else acts while it is open
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h = {ui::hint(ui::HintKey::UpDown, "hint.move")};
        if (!rows_.empty()) h.push_back(ui::hint(ui::HintKey::A, "settings.cores.assoc.hint.choose", true));
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    void reload() {
        rows_ = library_.systemCores();
        seen_ = *changes_;
    }

    // The cores of one system in two steps: Automatic and the groups the installed cores come in (Consoles, Computers, ...), then the cores of
    // the group. The core in use is marked in its group, and the cursor starts on its group.
    void openChoices(const SystemCore &system, PageStack &stack) {
        const std::vector<CoreChoice> choices = library_.coreChoices(system.id);
        std::vector<std::string> groups;   // in the order of kGroupOrder, then any other
        auto groupOf = [](const CoreChoice &c) { return c.group.empty() ? std::string("Other") : c.group; };
        static const char *const kGroupOrder[] = {"Consoles", "Computers", "Handhelds", "Other", "Ports", "RetroAchievements"};
        for (const char *g : kGroupOrder)
            for (const CoreChoice &c : choices)
                if (!c.id.empty() && groupOf(c) == g) { groups.push_back(g); break; }
        for (const CoreChoice &c : choices)
            if (!c.id.empty() && std::find(groups.begin(), groups.end(), groupOf(c)) == groups.end()) groups.push_back(groupOf(c));

        Library *library = &library_;
        const std::string key = system.id;
        const std::string name = getSystemName(system.name);
        std::shared_ptr<int> changes = changes_;
        // Makes the choice, closes `pagesToClose` pages and tells the page below when the file could not be written.
        auto choose = [library, key, changes](const std::string &id, int pagesToClose, PageStack &pages) {
            for (int i = 0; i < pagesToClose; ++i) pages.pop();
            if (library->chooseCore(key, id)) {
                ++*changes;
                return;
            }
            ResultSpec failed;   // nothing was changed: the file could not be written
            failed.kind = ResultSpec::Error;
            failed.title = ui::Text::key("settings.cores.assoc.failed");
            failed.body = ui::Text::key("settings.cores.assoc.failed.body");
            failed.whatToDo = ui::Text::key("settings.cores.assoc.failed.next");
            pages.push(std::unique_ptr<SettingsPage>(new ResultPage(failed)));
        };

        // Step 1: Automatic, then the groups.
        ChoiceSpec top;
        top.title = ui::Text::data(ui::format("settings.cores.assoc.choose", {name}));
        int cursor = 0;
        for (const CoreChoice &c : choices) {
            if (!c.id.empty()) continue;
            ChoiceItem item;
            item.title = ui::Text::key(c.group == "RetroAchievements" ? "settings.cores.assoc.automatic.ra" : "settings.cores.assoc.automatic");
            item.detail = ui::Text::data(c.core.empty() ? tr("settings.cores.assoc.automatic.none")
                                                        : c.core + (c.version.empty() ? "" : "  \xC2\xB7  " + c.version));
            top.items.push_back(item);
            if (c.current) top.current = 0;
        }
        const size_t groupStart = top.items.size();
        for (const std::string &group : groups) {
            int count = 0;
            bool inUse = false;
            for (const CoreChoice &c : choices)
                if (!c.id.empty() && groupOf(c) == group) { ++count; inUse = inUse || c.current; }
            ChoiceItem item;
            item.title = ui::Text::data(group);
            item.detail = ui::Text::data(ui::format(count == 1 ? "settings.cores.assoc.group.one" : "settings.cores.assoc.group.other", {std::to_string(count)}) +
                                         (inUse ? "  \xC2\xB7  " + tr("settings.cores.assoc.inuse") : std::string()));
            top.items.push_back(item);
            if (inUse) cursor = int(top.items.size()) - 1;
        }
        top.cursor = top.current == 0 ? 0 : cursor;
        top.closeOnChoose = false;
        top.onChosen = [choices, groups, groupStart, choose, groupOf](int index, PageStack &pages) {
            if (index < 0) return;
            if (size_t(index) < groupStart) {   // Automatic
                for (const CoreChoice &c : choices)
                    if (c.id.empty()) choose(c.id, 1, pages);
                return;
            }
            const size_t g = size_t(index) - groupStart;
            if (g >= groups.size()) return;

            // Step 2: the cores of that group, by name.
            ChoiceSpec second;
            second.title = ui::Text::data(groups[g]);
            std::vector<std::string> ids;
            for (const CoreChoice &c : choices) {
                if (c.id.empty() || groupOf(c) != groups[g]) continue;
                ChoiceItem item;
                item.title = ui::Text::data(c.core);
                item.detail = ui::Text::data(c.version);
                second.items.push_back(item);
                ids.push_back(c.id);
                if (c.current) second.current = int(ids.size()) - 1;
            }
            second.closeOnChoose = false;
            second.letterJump = true;   // many cores: the triggers jump by letter
            second.onChosen = [ids, choose](int pick, PageStack &inner) {
                if (pick >= 0 && pick < int(ids.size())) choose(ids[size_t(pick)], 2, inner);
            };
            pages.push(std::unique_ptr<SettingsPage>(new ChoicePage(second)));
        };
        stack.push(std::unique_ptr<SettingsPage>(new ChoicePage(top)));
    }

    Library &library_;
    std::shared_ptr<int> changes_;   // counts the choices made; the page reloads its rows when it moved
    int seen_ = 0;
    std::vector<SystemCore> rows_;
    int cursor_ = 0, first_ = 0, fit_ = 8;
};

}  // namespace

void openSystemCores(Library &library, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new SystemCoresPage(library))); }

void registerStrings(ui::Catalog &c) {
    c.set("settings.cores.assoc.title", "System to core association");
    c.set("settings.cores.assoc.count.one", "{1} system");
    c.set("settings.cores.assoc.count.other", "{1} systems");
    c.set("settings.cores.assoc.system", "System");
    c.set("settings.cores.assoc.core", "Core");
    c.set("settings.cores.assoc.version", "Version");
    c.set("settings.cores.assoc.none", "not associated");
    c.set("settings.cores.assoc.hint.choose", "Choose core");
    c.set("settings.cores.assoc.choose", "Core for {1}");
    c.set("settings.cores.assoc.automatic", "Automatic");
    c.set("settings.cores.assoc.automatic.ra", "Automatic (RetroAchievements)");
    c.set("settings.cores.assoc.automatic.none", "No core found");
    c.set("settings.cores.assoc.group.one", "{1} core");
    c.set("settings.cores.assoc.group.other", "{1} cores");
    c.set("settings.cores.assoc.inuse", "in use");
    c.set("settings.cores.assoc.empty", "No systems yet");
    c.set("settings.cores.assoc.empty.why", "Systems with games appear here once the game list is built.");
    c.set("settings.cores.assoc.failed", "Could not save the core");
    c.set("settings.cores.assoc.failed.body", "The choice was not saved. The system keeps the core it had.");
    c.set("settings.cores.assoc.failed.next", "Check that the SD card is writable, then try again.");
}

}  // namespace cores
}  // namespace patsgui
