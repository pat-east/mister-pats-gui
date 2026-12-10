#pragma once

// One playlist shown as a game list (docs: _vnext/vnext.md, "Game playlists"): the Favorites tab, and the view a tile of the Playlists tab
// opens (Recently played or one of the user's playlists). The same component for all of them; only the list id differs.

#include <string>
#include <vector>

#include "app/GameTab.h"
#include "app/GridPage.h"
#include "app/Tab.h"

namespace patsgui {

class PlaylistView : public GameTab {
public:
    PlaylistView(Services &services, const std::string &listId);

    const std::string &listId() const { return listId_; }

    bool update(float dt) override;
    void onShow() override;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &c) override;
    bool handle(Event e) override;
    std::vector<ui::Hint> hints() const override;

private:
    enum class Zone { Search, Games };

    bool focusedGame(GameInfo &out) const override;
    void libraryChanged(const GameRef &, bool) override { reload(); }
    bool listShowing() const override { return listLike(view_) && !items_.empty(); }

    bool isFavorites() const { return listId_ == kFavoritesList; }
    bool isRecent() const { return listId_ == kRecentList; }
    void refreshMeta();
    void reload();
    void filter(bool resetCursor);
    void ensureZone();
    void applySearch(const std::string &query);
    void move(int dx, int dy);
    void askRemove();
    ui::PageHeaderSpec headerSpec();
    void drawNoMatch(ui::Painter &p, const ui::Theme &t, const ui::Rect &area);
    void drawEmpty(ui::Painter &p, const ui::Theme &t, const ui::Rect &area);
    void drawGrid(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, bool small);
    void drawList(ui::Painter &p, const ui::Theme &t, const ui::Rect &area);

    std::string listId_, name_;
    std::vector<GameInfo> all_, items_;
    uint64_t seenRevision_ = ~uint64_t(0);
    int cursor_ = 0;
    ViewMode view_ = ViewMode::Grid;
    Zone zone_ = Zone::Games;
    GridPage grid_;
};

}  // namespace patsgui
