// Settings -> Library -> Missing box art: the games no cover could be found for, one row each with its system, and the way to ask again for one
// (A) or for all of them (Start; the button "Re-fetch all" at the top right of the window). A window over the Library page, rows in a table. The box art run asks libretro first, then TheGamesDB (with your API key) and ScreenScraper.fr (with your account,
// when its switch is on); a game ends up here when none of them had a cover. Asking again runs the same job as "Prepare box art" over just these
// games and shows the same progress and result pages.

#include <algorithm>

#include "app/EmptyPages.h"
#include "app/settings/StandardPages.h"
#include "app/settings/library/LibraryPages.h"
#include "ui-framework/kit/Buttons.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

class MissingCoversPage : public SettingsPage {
public:
    explicit MissingCoversPage(LibraryService *svc) : svc_(svc) { reload(); }

    PagePresentation presentation() const override { return PagePresentation::Modal; }   // a window over the Library page, drawn by the page itself

    bool update(float, PageStack &) override {
        // Back from the run: the list is read again (a game that got its cover is gone from it).
        if (reloadWhenIdle_ && !running()) { reloadWhenIdle_ = false; reload(); return true; }
        return false;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) override {
        // The window: the width of the large dialog (1812 x 860 design pixels), never larger than the screen minus its margin.
        p.fillRect(canvas, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
        const int margin = t.px(ui::Space::margin), pad = t.px(ui::Space::pad);
        const int w = std::min(t.px(1812), canvas.w - 2 * margin), h = std::min(t.px(860), canvas.h - 2 * margin);
        const ui::Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2, w, h};
        p.fillRoundedRect(panel, t.px(ui::Radius::panel), t.palette.surfaceHi);

        ui::PageHeaderSpec header;
        header.title = ui::Text::key("settings.library.missing.title");
        header.info = ui::Text::data(ui::format("settings.library.missing.total", {std::to_string(covers_.size())}));
        if (!covers_.empty()) {   // [re-run] Re-fetch all (Start): Up from the first row reaches it, A presses it
            header.hasAction = true;
            header.actionIcon = "arrow-repeat";
            header.actionLabel = ui::Text::key("settings.library.missing.retryAll.button");
            header.actionKey = ui::HintKey::Start;
            header.actionFocused = onButton_;
            header.actionReady = !running();
        }
        const ui::Rect body = ui::drawPageHeader(p, t, panel.inset(pad), header);
        if (covers_.empty()) {
            ui::drawEmptyPage(p, t, body, emptyPage("settings.library.missing.empty.title", "settings.library.missing.empty.why",
                                                    "settings.library.missing.empty.next"));
            return;
        }
        // Not there yet: the other names LaunchBox knows the games by would find more covers. One line above the table, gone once they are on the card.
        ui::Rect area = body;
        if (!svc_->launchBoxNamesPresent()) {
            const int tipH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body)) + t.px(16);
            ui::drawLabel(p, t, {area.x, area.y, area.w, tipH}, ui::Text::key("settings.library.missing.tip").str(), ui::TextRole::Body,
                          ui::TextTier::Muted, ui::Align::Left);
            area.y += tipH;
            area.h -= tipH;
        }
        // A table: the game, its system and the key that asks again for it, at the right end of the row.
        const std::string key = "(" + ui::buttonName(t.buttonLayout(), ui::PadButton::A) + ")";
        std::vector<ui::TableRow> rows;
        for (const MissingCover &c : covers_) {
            ui::TableCell game, system, act;
            game.text = c.title;
            system.text = c.system;
            system.dim = true;
            act.text = key;
            act.dim = true;
            rows.push_back({game, system, act});
        }
        auto col = [](const char *k, int weight) { ui::TableColumn c; c.header = ui::Text::key(k); c.weight = weight; return c; };
        std::vector<ui::TableColumn> cols;
        const int gameW = t.compact() ? 56 : 62, systemW = 30;   // the system stays on the CRT displays, the key column is what is left
        cols = {col("settings.library.missing.col.game", gameW), col("settings.library.missing.col.system", systemW), col("settings.library.missing.col.action", 100 - gameW - systemW)};
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
        fit_ = std::max(1, ui::drawTable(p, t, area, cols, rows, onButton_ ? -1 : cursor_, first_));
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(covers_.size());
        switch (event) {
            case Event::Up:
                if (count > 0 && cursor_ == 0 && !onButton_) onButton_ = true;   // from the first row to the button in the header
                else if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, -1);
                return true;
            case Event::Down:
                if (onButton_) onButton_ = false;
                else cursor_ = ui::ListLayout::move(cursor_, count, 1);
                return true;
            case Event::Left: if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, -std::max(1, fit_ - 1)); return true;   // a page: the visible rows
            case Event::Right: if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, std::max(1, fit_ - 1)); return true;
            case Event::Confirm:
                if (running()) return true;
                if (onButton_) { if (count > 0) retry({}, stack); return true; }
                if (cursor_ >= 0 && cursor_ < count) retry({covers_[size_t(cursor_)].path}, stack);
                return true;
            case Event::Start:
                if (count > 0 && !running()) retry({}, stack);
                return true;
            case Event::Back: stack.pop(); return true;
            default: return true;   // a dialog takes every event
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        if (!covers_.empty()) {
            h.push_back(ui::hint(ui::HintKey::A, onButton_ ? "settings.library.missing.retryAll" : "settings.library.missing.retry", true));
            if (!onButton_) h.push_back(ui::hint(ui::HintKey::Start, "settings.library.missing.retryAll", false));
        }
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    bool running() const {
        const ArtworkProgress a = svc_->artwork();
        return a.state == ArtworkProgress::State::Preparing || a.state == ArtworkProgress::State::Working;
    }

    void reload() {
        covers_ = svc_->missingCovers();
        cursor_ = covers_.empty() ? 0 : std::min(cursor_, int(covers_.size()) - 1);
        if (covers_.empty()) onButton_ = false;
    }

    void retry(const std::vector<std::string> &paths, PageStack &stack) {
        svc_->retryCovers(paths);
        reloadWhenIdle_ = true;
        openArtworkRun(*svc_, stack);   // the progress, then the result (the same pages as "Prepare box art")
    }

    LibraryService *svc_;
    std::vector<MissingCover> covers_;
    int cursor_ = 0, first_ = 0, fit_ = 8;
    bool onButton_ = false;
    bool reloadWhenIdle_ = false;
};

}  // namespace

std::unique_ptr<SettingsPage> makeMissingCovers(LibraryService &svc) { return std::unique_ptr<SettingsPage>(new MissingCoversPage(&svc)); }
void openMissingCovers(LibraryService &svc, PageStack &pages) { pages.push(makeMissingCovers(svc)); }

void registerMissingStrings(ui::Catalog &c) {
    c.set("settings.library.missing.title", "Missing box art");
    c.set("settings.library.missing.total", "{1} games");
    c.set("settings.library.missing.empty.title", "No covers missing");
    c.set("settings.library.missing.empty.why", "Games that no cover was found for are listed here after Prepare box art.");
    c.set("settings.library.missing.empty.next", "Run Prepare box art. Add your TheGamesDB key or your ScreenScraper account to look in more places.");
    c.set("settings.library.missing.tip", "Tip: Game info with LaunchBox finds more covers.");
    c.set("settings.library.missing.retry", "Re-fetch");
    c.set("settings.library.missing.retryAll", "Re-fetch all");
    c.set("settings.library.missing.retryAll.button", "Re-fetch all");
    c.set("settings.library.missing.col.game", "Game");
    c.set("settings.library.missing.col.system", "System");
    c.set("settings.library.missing.col.action", "");
}

}  // namespace library
}  // namespace patsgui
