#include "app/settings/HelpSettings.h"

#include <algorithm>

#include "app/settings/StandardPages.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using namespace menu;

const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory help{"help", "Help", Cond::Always, {}};
        help.rows = {
            action("help.keyboard", "Keyboard",
                   "The keys of a physical keyboard and the controller button each one stands for. A keyboard is enough to use the whole GUI.",
                   "New in the new GUI"),
        };
        return help;
    }();
    return category;
}

// One line of the list: the keys, and what they do. The keys are the same in every language; the words are catalog keys.
struct KeyLine { const char *keys; const char *what; };
const KeyLine kLines[] = {
    {"Arrow keys", "settings.help.keyboard.move"},
    {"A, Space", "settings.help.keyboard.a"},
    {"B, Esc", "settings.help.keyboard.b"},
    {"Return", "settings.help.keyboard.start"},
    {"X", "settings.help.keyboard.x"},
    {"Y, Z", "settings.help.keyboard.y"},
    {"Ctrl + Left / Right", "settings.help.keyboard.tabs"},
    {"Shift", "settings.help.keyboard.select"},
    {"Shift + Return", "settings.help.keyboard.chord"},
    {"1 to 9, F1 to F9", "settings.help.keyboard.number"},
    {"S", "settings.help.keyboard.search"},
    {", and .", "settings.help.keyboard.letters"},
    {"Page up / down, Tab", "settings.help.keyboard.pages"},
};
constexpr int kLineCount = int(sizeof(kLines) / sizeof(kLines[0]));

// A window over the Settings panes, drawn by the page itself, with a table of the keys. It scrolls where the screen is small.
class KeyboardPage : public SettingsPage {
public:
    PagePresentation presentation() const override { return PagePresentation::Modal; }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) override {
        p.fillRect(canvas, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
        const int margin = t.px(ui::Space::margin), pad = t.px(ui::Space::pad);
        const int w = std::min(t.px(1500), canvas.w - 2 * margin), h = std::min(t.px(860), canvas.h - 2 * margin);
        const ui::Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2, w, h};
        p.fillRoundedRect(panel, t.px(ui::Radius::panel), t.palette.surfaceHi);

        ui::PageHeaderSpec header;
        header.title = ui::Text::key("settings.help.keyboard.title");
        const ui::Rect body = ui::drawPageHeader(p, t, panel.inset(pad), header);

        std::vector<ui::TableRow> rows;
        for (const KeyLine &line : kLines) {
            ui::TableCell keys, what;
            keys.text = line.keys;
            keys.bold = true;
            what.text = ui::Text::key(line.what).str();
            rows.push_back({keys, what});
        }
        auto col = [](const char *k, int weight) { ui::TableColumn c; c.header = ui::Text::key(k); c.weight = weight; return c; };
        const std::vector<ui::TableColumn> cols = {col("settings.help.keyboard.col.keys", 36), col("settings.help.keyboard.col.does", 64)};
        first_ = std::max(0, std::min(first_, kLineCount - fit_));
        fit_ = std::max(1, ui::drawTable(p, t, body, cols, rows, cursor_, first_));
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
        if (cursor_ < first_) first_ = cursor_;
    }

    bool handle(Event event, PageStack &stack) override {
        switch (event) {
            case Event::Up: cursor_ = ui::ListLayout::move(cursor_, kLineCount, -1); return true;
            case Event::Down: cursor_ = ui::ListLayout::move(cursor_, kLineCount, 1); return true;
            case Event::Back: case Event::Confirm: case Event::Start: stack.pop(); return true;
            default: return true;   // a dialog takes every event
        }
    }

    std::vector<ui::Hint> hints() const override {
        return {ui::hint(ui::HintKey::B, "settings.help.keyboard.close", true)};
    }

private:
    int cursor_ = 0, first_ = 0, fit_ = kLineCount;
};

void strings(ui::Catalog &c) {
    registerTable(c, table());
    c.set("settings.help.keyboard.title", "Keyboard");
    c.set("settings.help.keyboard.close", "Close");
    c.set("settings.help.keyboard.col.keys", "Keys");
    c.set("settings.help.keyboard.col.does", "Same as");
    c.set("settings.help.keyboard.move", "D-pad: move");
    c.set("settings.help.keyboard.a", "A: open, or start the game");
    c.set("settings.help.keyboard.b", "B: back (hold: remove from Recently played)");
    c.set("settings.help.keyboard.start", "Start");
    c.set("settings.help.keyboard.x", "X (hold: add to Favorites or a playlist)");
    c.set("settings.help.keyboard.y", "Y: cycle the view");
    c.set("settings.help.keyboard.tabs", "L1 / R1: previous / next tab");
    c.set("settings.help.keyboard.select", "Select (pressed on its own)");
    c.set("settings.help.keyboard.chord", "Start + Select: Return to MiSTer menu");
    c.set("settings.help.keyboard.number", "Go to the 1st to 9th tab shown");
    c.set("settings.help.keyboard.search", "Search");
    c.set("settings.help.keyboard.letters", "L2 / R2: previous / next initial letter");
    c.set("settings.help.keyboard.pages", "Next or previous tab");
}

}  // namespace

std::vector<VisibleRow> HelpSettings::rows(const MenuState &state) const { return visibleRows(table(), state); }

bool HelpSettings::activate(const std::string &rowId, PageStack &pages) {
    if (rowId == "help.keyboard") {
        pages.push(std::unique_ptr<SettingsPage>(new KeyboardPage()));
        return true;
    }
    return false;
}

bool HelpSettings::openPage(const std::string &pageId, PageStack &pages) {
    if (pageId != "keyboard") return false;
    pages.push(std::unique_ptr<SettingsPage>(new KeyboardPage()));
    return true;
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(HelpSettings, strings);

}  // namespace patsgui
