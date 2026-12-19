// Settings -> Library -> Missing box art: the games no cover could be found for, one row each with its system, and the way to ask again for one
// (A) or for all of them (Start). The box art run asks libretro first, then TheGamesDB (with your API key) and ScreenScraper.fr (with your account,
// when its switch is on); a game ends up here when none of them had a cover. Asking again runs the same job as "Prepare box art" over just these
// games and shows the same progress and result pages.

#include <algorithm>

#include "app/EmptyPages.h"
#include "app/settings/StandardPages.h"
#include "app/settings/library/LibraryPages.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

class MissingCoversPage : public SettingsPage {
public:
    explicit MissingCoversPage(LibraryService *svc) : svc_(svc) { reload(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        // Back from the run: the list is read again (a game that got its cover is gone from it).
        if (reloadWhenIdle_ && !running()) { reloadWhenIdle_ = false; reload(); return true; }
        return false;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        ui::PageHeaderSpec header;
        header.title = ui::Text::key("settings.library.missing.title");
        header.info = ui::Text::data(ui::format("settings.library.missing.total", {std::to_string(covers_.size())}));
        const ui::Rect body = ui::drawPageHeader(p, t, content, header);
        if (covers_.empty()) {
            ui::drawEmptyPage(p, t, body, emptyPage("settings.library.missing.empty.title", "settings.library.missing.empty.why",
                                                    "settings.library.missing.empty.next"));
            return;
        }
        const ui::Density density = ui::Density::Dense;
        ui::Rect listArea = ui::readingColumn(t, body);
        // Not there yet: the other names LaunchBox knows the games by would find more covers. One line above the list, gone once they are on the card.
        if (!svc_->launchBoxNamesPresent()) {
            const int tipH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body)) + t.px(24);
            ui::drawLabel(p, t, {listArea.x, listArea.y, listArea.w, tipH}, ui::Text::key("settings.library.missing.tip").str(), ui::TextRole::Body,
                          ui::TextTier::Muted, ui::Align::Left);
            listArea.y += tipH;
            listArea.h -= tipH;
        }
        layout_.configure({listArea.x, listArea.y, listArea.w - ui::scrollbarGutter(t), listArea.h},
                          ui::listItemFrameHeight(t, false, density), ui::listItemPitch(t, false, density));
        layout_.ensureVisible(cursor_);
        p.pushClip(listArea.inset(-t.px(4)));
        const int first = layout_.scroll();
        const int last = std::min(int(covers_.size()), first + layout_.visibleRows());
        for (int i = first; i < last; ++i) {
            const MissingCover &c = covers_[size_t(i)];
            ui::ListItemSpec spec;
            spec.kind = ui::ListItemKind::Value;
            spec.title = ui::Text::data(c.title);
            spec.value = ui::Text::data(c.system);
            ui::ListItemState state;
            state.cursor = i == cursor_;
            ui::drawListItem(p, t, layout_.row(i), spec, state);
        }
        ui::drawScrollbar(p, t, listArea, int(covers_.size()), layout_.visibleRows(), layout_.scroll());
        p.popClip();
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(covers_.size());
        switch (event) {
            case Event::Up: cursor_ = ui::ListLayout::move(cursor_, count, -1); return true;
            case Event::Down: cursor_ = ui::ListLayout::move(cursor_, count, 1); return true;
            case Event::Left: cursor_ = ui::ListLayout::move(cursor_, count, -layout_.pageStep()); return true;   // a page: the visible rows
            case Event::Right: cursor_ = ui::ListLayout::move(cursor_, count, layout_.pageStep()); return true;
            case Event::Confirm:
                if (cursor_ >= 0 && cursor_ < count && !running()) retry({covers_[size_t(cursor_)].path}, stack);
                return true;
            case Event::Start:
                if (count > 0 && !running()) retry({}, stack);
                return true;
            case Event::Back: stack.pop(); return true;
            default: return true;
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        if (!covers_.empty()) {
            h.push_back(ui::hint(ui::HintKey::A, "settings.library.missing.retry", true));
            h.push_back(ui::hint(ui::HintKey::Start, "settings.library.missing.retryAll", false));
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
    }

    void retry(const std::vector<std::string> &paths, PageStack &stack) {
        svc_->retryCovers(paths);
        reloadWhenIdle_ = true;
        openArtworkRun(*svc_, stack);   // the progress, then the result (the same pages as "Prepare box art")
    }

    LibraryService *svc_;
    std::vector<MissingCover> covers_;
    int cursor_ = 0;
    bool reloadWhenIdle_ = false;
    ui::ListLayout layout_;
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
    c.set("settings.library.missing.retry", "Try again");
    c.set("settings.library.missing.retryAll", "Try all again");
}

}  // namespace library
}  // namespace patsgui
