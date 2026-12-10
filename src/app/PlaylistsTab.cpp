// Playlists tab (docs: _vnext/vnext.md, "Game playlists"): the built-in lists (Favorites, Recently played) and the user's playlists as tiles,
// built-in first, then by name; A opens one as a game list (PlaylistView), B goes back to the tiles. The tab is in the row only while at least
// one playlist of the user's exists and Settings -> Interface -> Tabs -> "Show Playlists tab" is on (the shell decides, PatsGui.cpp).

#include <map>
#include <memory>

#include "app/GridPage.h"
#include "app/PlaylistView.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

class PlaylistsTab : public TabView {
public:
    explicit PlaylistsTab(Services &services) : services_(services), library_(services.library) { reload(); }

    bool update(float dt) override {
        if (view_) return view_->update(dt);
        if (!shown_ || library_.revision() == revision_) return false;
        reload();
        return true;
    }

    void onShow() override {
        shown_ = true;
        view_.reset();
        library_.refresh();
        reload();
    }

    void onHide() override {
        shown_ = false;
        if (view_) view_->onHide();
        view_.reset();
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &c) override {
        if (view_) { view_->draw(p, t, c); return; }
        ui::PageHeaderSpec header;
        header.title = ui::Text::key("tab.playlists");
        if (!lists_.empty()) header.info = ui::Text::data(gridInfo(ViewMode::Grid, cursor_ + 1, int(lists_.size())));
        const ui::Rect body = ui::drawPageHeader(p, t, c, header);
        GridPage::Options o;
        o.secondLine = true;   // the number of games under the name
        const int side = t.px(120);
        grid_.draw(p, t, body, false, int(lists_.size()), cursor_, true, o, [&](int i, bool, GridTile &tile) {
            const PlaylistInfo &l = lists_[size_t(i)];
            tile.label = l.name;
            tile.sublabel = ui::format(l.count == 1 ? "playlists.games.one" : "playlists.games.other", {std::to_string(l.count)});
            ui::IconPtr &icon = icons_[l.icon + "@" + std::to_string(side)];
            if (!icon) icon = ui::makeBootstrapIcon(l.icon, side, side);
            tile.icon = icon;
            return true;
        });
    }

    bool handle(Event e) override {
        if (view_) {
            if (view_->handle(e)) return true;
            if (e == Event::Back) {   // not used by the list (a search to clear, a dialog): back to the tiles
                view_->onHide();
                view_.reset();
                reload();
                return true;
            }
            return false;
        }
        const int count = int(lists_.size());
        switch (e) {
            case Event::Up:    cursor_ = grid_.move(cursor_, count, 0, -1); return true;
            case Event::Down:  cursor_ = grid_.move(cursor_, count, 0, 1); return true;
            case Event::Left:  cursor_ = grid_.move(cursor_, count, -1, 0); return true;
            case Event::Right: cursor_ = grid_.move(cursor_, count, 1, 0); return true;
            case Event::Confirm:
                if (cursor_ >= 0 && cursor_ < count) {
                    view_.reset(new PlaylistView(services_, lists_[size_t(cursor_)].id));
                    view_->onShow();
                }
                return true;
            default: return false;
        }
    }

    std::vector<ui::Hint> hints() const override {
        if (view_) {
            std::vector<ui::Hint> h = view_->hints();
            if (view_->locked()) return h;
            bool namesB = false;
            for (const ui::Hint &x : h) namesB = namesB || (x.key == ui::HintKey::B && !x.hold);
            if (!namesB) h.push_back(ui::hint(ui::HintKey::B, "playlists.back", true));
            return h;
        }
        if (lists_.empty()) return {};
        return {ui::hint(ui::HintKey::Dpad, "hint.move", true), ui::hint(ui::HintKey::A, "hint.open", true)};
    }

    bool redrawPreview(ui::Painter &p, const ui::Theme &t, ui::Rect &damage) override { return view_ && view_->redrawPreview(p, t, damage); }
    bool locked() const override { return view_ && view_->locked(); }
    bool dialogOpen() const override { return view_ && view_->dialogOpen(); }
    bool wantsText() const override { return view_ && view_->wantsText(); }
    std::string favoriteKey() const override { return view_ ? view_->favoriteKey() : std::string(); }
    std::string removeKey() const override { return view_ ? view_->removeKey() : std::string(); }

private:
    void reload() {
        const std::string keep = (cursor_ >= 0 && cursor_ < int(lists_.size())) ? lists_[size_t(cursor_)].id : std::string();
        lists_ = library_.playlists();   // built-in first, then by name (the Library's order)
        revision_ = library_.revision();
        for (size_t i = 0; i < lists_.size(); ++i)
            if (lists_[i].id == keep) cursor_ = int(i);
        cursor_ = std::max(0, std::min(cursor_, int(lists_.size()) - 1));
    }

    Services &services_;
    Library &library_;
    std::vector<PlaylistInfo> lists_;
    uint64_t revision_ = ~uint64_t(0);
    bool shown_ = false;
    int cursor_ = 0;
    GridPage grid_;
    std::map<std::string, ui::IconPtr> icons_;
    std::unique_ptr<PlaylistView> view_;
};

void strings(ui::Catalog &c) {
    c.set("playlists.games.one", "{1} game");
    c.set("playlists.games.other", "{1} games");
    c.set("playlists.back", "Back to playlists");
}

}  // namespace
PATSGUI_REGISTER_TAB(Tab::Playlists, PlaylistsTab, strings);
}  // namespace patsgui
