#include "app/settings/HelpSettings.h"

#include <algorithm>

#include "app/settings/StandardPages.h"
#include "app/settings/help/SupportQr.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using namespace menu;

const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory help{"help", "Help & Support", Cond::Always, {}};
        help.rows = {
            heading("help.heading.help", "Help"),
            action("help.keyboard", "Keyboard",
                   "The keys of a physical keyboard and the controller button each one stands for. A keyboard is enough to use the whole GUI.",
                   "New in the new GUI"),
            heading("help.heading.support", "Support"),
            action("help.support", "Support this project",
                   "Open source, and it stays that way. Support me by recommending the project. I post about updates and MiSTer on Patreon.",
                   "New in the new GUI"),
            action("help.report", "Found a bug or a feature is missing?",
                   "I am happy about every report, whatever it is about. Just open an issue on GitHub.",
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

// "Support this project" and "Found a bug": a title, a sentence if there is one, the QR code of an address with the logo in the middle and the
// address itself, everything at once on every display.
class LinkPage : public SettingsPage {
public:
    LinkPage(const char *titleKey, const char *textKey, const support::Code &code) : titleKey_(titleKey), textKey_(textKey), code_(code) {}

    PagePresentation presentation() const override { return PagePresentation::Modal; }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) override {
        p.fillRect(canvas, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
        const bool compact = t.compact();
        const int margin = compact ? 4 : t.px(ui::Space::margin), pad = compact ? 8 : t.px(ui::Space::pad), gap = compact ? 4 : t.px(ui::Space::titleGap);
        const int titleH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
        const int linkH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));
        const int width = std::min(canvas.w - 2 * margin, t.px(1120));
        const std::string text = textKey_ ? ui::Text::key(textKey_).str() : std::string();
        const std::vector<std::string> lines = text.empty() ? std::vector<std::string>() : ui::wrapText(p, t, text, ui::TextRole::Body, false, width - 2 * pad);
        const int textH = int(lines.size()) * linkH;
        const int fixed = 2 * pad + titleH + textH + linkH + 2 * gap;

        // Whole, even pixels for a module: sharp edges, and the 240 line squeeze keeps every module the same height.
        const int modules = code_.size + 2 * kQuiet;
        const int room = std::min(canvas.h - 2 * margin - fixed, compact ? canvas.w - 2 * (margin + pad) : t.px(620));
        const int module = std::max(2, room / modules / 2 * 2);
        const int side = module * modules;

        const int w = std::max(width, side + 2 * pad);
        const int h = fixed + side;
        const ui::Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2 / 2 * 2, w, h};
        p.fillRoundedRect(panel, t.px(ui::Radius::panel), t.palette.surfaceHi);

        int y = panel.y + pad;
        ui::drawLabel(p, t, {panel.x, y, panel.w, titleH}, ui::Text::key(titleKey_).str(), ui::TextRole::Heading,
                      ui::TextTier::Primary, ui::Align::Center, true);
        y += titleH;
        for (const std::string &line : lines) {
            ui::drawLabel(p, t, {panel.x, y, panel.w, linkH}, line, ui::TextRole::Body, ui::TextTier::Primary, ui::Align::Center, false);
            y += linkH;
        }
        y = (y + gap + 1) / 2 * 2;
        drawCode(p, {panel.x + (panel.w - side) / 2, y, side, side}, module, code_);
        // The address without its scheme where the whole of it does not fit the line (CRT 240p); the code always carries all of it.
        std::string url = code_.url;
        if (p.measure(ui::FontRole::Regular, t.size(ui::TextRole::Body), url) > panel.w - 2 * pad && url.compare(0, 8, "https://") == 0)
            url.erase(0, 8);
        ui::drawLabel(p, t, {panel.x, y + side + gap, panel.w, linkH}, url, ui::TextRole::Body, ui::TextTier::Primary, ui::Align::Center, false);
    }

    bool handle(Event event, PageStack &stack) override {
        if (event == Event::Back || event == Event::Confirm || event == Event::Start) stack.pop();
        return true;   // a dialog takes every event
    }

    std::vector<ui::Hint> hints() const override { return {ui::hint(ui::HintKey::AB, "settings.help.link.close", true)}; }

private:
    const char *titleKey_, *textKey_;
    const support::Code &code_;
    static constexpr int kQuiet = 2;                       // the white border a scanner needs, in modules
    static constexpr int kLogoCols = 9, kLogoRows = 11;    // modules the logo covers; error correction H makes up for them

    // Black on white whatever the color theme: a scanner needs the contrast.
    static void drawCode(ui::Painter &p, const ui::Rect &area, int module, const support::Code &code) {
        const ui::Color white{255, 255, 255, 255}, black{0, 0, 0, 255};
        p.fillRect(area, white);
        const int x0 = area.x + kQuiet * module, y0 = area.y + kQuiet * module;
        for (int row = 0; row < code.size; ++row)
            for (int col = 0; col < code.size; ++col)
                if (code.rows[row][col] == '#') p.fillRect({x0 + col * module, y0 + row * module, module, module}, black);

        const ui::Rect box{x0 + (code.size - kLogoCols) / 2 * module, y0 + (code.size - kLogoRows) / 2 * module,
                           kLogoCols * module, kLogoRows * module};
        p.fillRect(box, white);
        // The logo at the height of the box, each pixel the average of the logo pixels it stands for.
        const int h = box.h - module, w = h * support::kLogoWidth / support::kLogoHeight;
        const int left = box.x + (box.w - w) / 2, top = box.y + (box.h - h) / 2;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int sx = x * support::kLogoWidth / w, ex = std::max(sx + 1, (x + 1) * support::kLogoWidth / w);
                const int sy = y * support::kLogoHeight / h, ey = std::max(sy + 1, (y + 1) * support::kLogoHeight / h);
                int ink = 0;
                for (int j = sy; j < ey; ++j)
                    for (int i = sx; i < ex; ++i) ink += support::kLogo[j][i] == '#';
                const uint8_t v = uint8_t(255 - 255 * ink / ((ex - sx) * (ey - sy)));
                if (v < 255) p.fillRect({left + x, top + y, 1, 1}, ui::Color{v, v, v, 255});
            }
    }
};

void strings(ui::Catalog &c) {
    registerTable(c, table());
    c.set("settings.help.support.title", "Support this project");
    c.set("settings.help.report.title", "Found a bug or a feature is missing?");
    c.set("settings.help.report.text", "Every report is welcome. Open an issue:");
    c.set("settings.help.link.close", "Close");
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
    if (rowId == "help.support") {
        pages.push(std::unique_ptr<SettingsPage>(new LinkPage("settings.help.support.title", nullptr, support::kPatreon)));
        return true;
    }
    if (rowId == "help.report") {
        pages.push(std::unique_ptr<SettingsPage>(new LinkPage("settings.help.report.title", "settings.help.report.text", support::kGithub)));
        return true;
    }
    if (rowId == "help.keyboard") {
        pages.push(std::unique_ptr<SettingsPage>(new KeyboardPage()));
        return true;
    }
    return false;
}

bool HelpSettings::openPage(const std::string &pageId, PageStack &pages) {
    if (pageId == "support") return activate("help.support", pages);
    if (pageId == "report") return activate("help.report", pages);
    if (pageId != "keyboard") return false;
    pages.push(std::unique_ptr<SettingsPage>(new KeyboardPage()));
    return true;
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(HelpSettings, strings);

}  // namespace patsgui
