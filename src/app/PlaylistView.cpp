#include "app/PlaylistView.h"
#include "app/SystemNames.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

#include "app/EmptyPages.h"
#include "app/Hints.h"
#include "app/LetterJump.h"
#include "app/SearchHeader.h"
#include "ui-framework/kit/Grid.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

std::string lower(std::string s) {
    for (char &ch : s) ch = char(std::tolower((unsigned char)ch));
    return s;
}

bool before(const GameInfo &a, const GameInfo &b) {
    const std::string x = lower(a.title), y = lower(b.title);
    return x != y ? x < y : a.title < b.title;
}

}  // namespace

PlaylistView::PlaylistView(Services &s, const std::string &listId) : GameTab(s), listId_(listId) {
    view_ = viewFromInt(library_.favoritesView());   // one remembered view for every playlist
    refreshMeta();
    reload();
}

void PlaylistView::refreshMeta() {
    name_.clear();
    for (const PlaylistInfo &info : library_.playlists())
        if (info.id == listId_) name_ = info.name;
    if (name_.empty()) name_ = ui::Text::key(isRecent() ? "playlist.recent" : "tab.favorites").str();
}

bool PlaylistView::update(float dt) {
    const bool wantPreview = listLike(view_) && cursor_ < int(items_.size());
    bool changed = updateGlue(dt, wantPreview ? items_[size_t(cursor_)].ref : GameRef());
    if (library_.revision() != seenRevision_) { reload(); changed = true; }
    return changed;
}

void PlaylistView::onShow() {
    GameTab::onShow();
    library_.refresh();
    refreshMeta();
    reload();
}

void PlaylistView::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &c) {
    normalizeView(view_);
    const ui::Rect body = ui::drawPageHeader(p, t, c, headerSpec());   // always, also when empty (D12)
    if (all_.empty()) drawEmpty(p, t, body);
    else if (items_.empty()) drawNoMatch(p, t, body);
    else if (listLike(view_)) drawList(p, t, body);
    else drawGrid(p, t, body, view_ == ViewMode::Small);
    drawOverlays(p, t);
}

bool PlaylistView::handle(Event e) {
    ConfirmRemove::Result removal;
    switch (handleOverlay(e, removal)) {
        case Overlay::None: break;
        case Overlay::Used: return true;
        case Overlay::SearchSubmitted: applySearch(search_.query()); if (!items_.empty()) zone_ = Zone::Games; return true;
        case Overlay::RemovalConfirmed: applyRemoval(removal); return true;   // the game that was asked about, whatever the list did meanwhile
    }
    if (all_.empty()) return false;
    ensureZone();
    {   // Start brings the cursor to the field, A (or Start on the field) opens the keyboard; B on the field clears the query
        SearchHeader::Out out;
        if (search_.handle(e, zone_ == Zone::Search, out)) {
            if (out == SearchHeader::Out::Cleared) { applySearch(std::string()); zone_ = Zone::Search; }
            if (out == SearchHeader::Out::FocusField) zone_ = Zone::Search;
            return true;
        }
    }
    switch (e) {
        case Event::Up:
            if (zone_ == Zone::Games) move(0, -1);
            return true;
        case Event::Down:
            if (zone_ == Zone::Search) { if (!items_.empty()) zone_ = Zone::Games; }
            else move(0, 1);
            return true;
        case Event::Left:  if (zone_ == Zone::Games) move(-1, 0); return true;
        case Event::Right: if (zone_ == Zone::Games) move(1, 0); return true;
        case Event::Confirm:
            if (zone_ == Zone::Games) play(items_[size_t(cursor_)].ref);   // (A on the field was taken by the search header)
            return true;
        case Event::Select:     // Classic: Select opens the Game options
            if (zone_ == Zone::Games && !items_.empty()) openOptions(items_[size_t(cursor_)].ref);
            return true;
        case Event::Y:
            if (items_.empty()) return false;
            view_ = nextView(view_);
            library_.setFavoritesView(viewToInt(view_));
            return true;
        case Event::XHold:
            if (zone_ == Zone::Games && !items_.empty()) askRemove();
            return true;
        case Event::LetterPrev:
        case Event::LetterNext:
            if (zone_ == Zone::Games && !isRecent()) {   // Recently played is in time order: a letter means nothing there
                const int target = LetterJump::step(items_, cursor_, e == Event::LetterNext ? 1 : -1, notice_);   // Classic's rule
                if (target != cursor_) {
                    cursor_ = target;
                    if (listLike(view_)) list_.showRowAtTop(); else grid_.showRowAtTop();   // the row of the letter goes to the top
                }
            }
            return true;
        default: return false;
    }
}

std::vector<ui::Hint> PlaylistView::hints() const {
    std::vector<ui::Hint> overlay;
    if (overlayHints(overlay)) return overlay;
    if (all_.empty()) return {};
    if (zone_ == Zone::Games && !items_.empty()) {
        hints::Browse b;
        b.list = listLike(view_);
        b.addTo = false;                    // inside a list the hold takes the game out of it
        b.favorite = isFavorites();         // every game in Favorites is one: the hold removes it
        b.removeFromList = !isFavorites();  // another list: "Remove from list"
        b.jump = !isRecent();
        return hints::browseGames(b);
    }
    return hints::searchField(search_.hasQuery(), !items_.empty());
}

bool PlaylistView::focusedGame(GameInfo &out) const {
    if (zone_ != Zone::Games || cursor_ < 0 || cursor_ >= int(items_.size())) return false;
    out = items_[size_t(cursor_)];
    return true;
}

// ---- data

void PlaylistView::reload() {
    seenRevision_ = library_.revision();
    all_ = library_.playlistGames(listId_);
    if (!isRecent()) std::stable_sort(all_.begin(), all_.end(), before);
    filter(false);
    list_.invalidateDetail();
}

// Rebuilds the visible list from the full one and the submitted search. `resetCursor` for a new query.
void PlaylistView::filter(bool resetCursor) {
    if (!search_.hasQuery()) {
        items_ = all_;
    } else {
        items_.clear();
        for (const GameInfo &g : all_)
            if (search_.matches(g)) items_.push_back(g);   // the library's rule, as everywhere
    }
    if (resetCursor) cursor_ = 0;
    cursor_ = std::min(cursor_, std::max(0, int(items_.size()) - 1));
    ensureZone();
}

void PlaylistView::ensureZone() {
    if (items_.empty()) zone_ = Zone::Search;
}

void PlaylistView::applySearch(const std::string &query) {
    search_.setQuery(query);
    filter(true);
    zone_ = Zone::Search;
}

void PlaylistView::move(int dx, int dy) {
    const int count = int(items_.size());
    if (listLike(view_)) {
        if (dy < 0 && list_.onTop(cursor_)) { zone_ = Zone::Search; return; }
        cursor_ = list_.move(cursor_, count, dx, dy);
    } else {
        if (dy < 0 && grid_.onTopRow(cursor_)) { zone_ = Zone::Search; return; }
        cursor_ = grid_.move(cursor_, count, dx, dy);
    }
}

// The one removal question, by list: Favorites asks as always, Recently played as on Home, a user list "Remove from <name>?".
void PlaylistView::askRemove() {
    const GameInfo &g = items_[size_t(cursor_)];
    if (isFavorites()) confirm_.ask(ConfirmRemove::What::Favorite, g);
    else if (isRecent()) askRemoveRecent(g);
    else requestRemoveFromList(g, listId_, name_);
}

// ---- drawing

ui::PageHeaderSpec PlaylistView::headerSpec() {
    ui::PageHeaderSpec h;
    h.title = isFavorites() ? ui::Text::key("tab.favorites") : ui::Text::data(name_);
    search_.setPlaceholder(isFavorites() ? ui::Text::key("search.favorites") : ui::Text::data(ui::format("search.system", {name_})));
    search_.fill(h, zone_ == Zone::Search && !all_.empty());
    if (!items_.empty()) h.info = ui::Text::data(gridInfo(view_, cursor_ + 1, int(items_.size())));
    return h;
}

void PlaylistView::drawEmpty(ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
    if (isFavorites()) {
        ui::drawEmptyPage(p, t, body, emptyPage("favorites.empty.title", "favorites.empty.why", "favorites.empty.next"));
    } else if (isRecent()) {
        ui::drawEmptyPage(p, t, body, emptyPage("playlist.recent.empty.title", "playlist.recent.empty.why", "playlist.recent.empty.next"));
    } else {
        ui::EmptyPageSpec page = emptyPage("playlist.empty.title", "playlist.empty.why", "playlist.empty.next");
        page.why = ui::Text::data(ui::format("playlist.empty.why", {name_}));
        page.next = ui::Text::data(ui::format("playlist.empty.next", {name_}));
        ui::drawEmptyPage(p, t, body, page);
    }
}

void PlaylistView::drawNoMatch(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    ui::EmptyPageSpec page = isFavorites() ? emptyPage("favorites.nomatch.title", "favorites.nomatch.why", "empty.search.next")
                                           : emptyPage("empty.search.title", "empty.search.why", "empty.search.next");
    page.why = ui::Text::data(ui::format(isFavorites() ? "favorites.nomatch.why" : "empty.search.why", {search_.query()}));
    ui::drawEmptyPage(p, t, area, page);
}

void PlaylistView::drawGrid(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, bool small) {
    GridPage::Options o;
    o.secondLine = true;                 // a game can be of any system: the caption names it (D6)
    o.favoriteMark = !isFavorites();     // in Favorites every tile is one, so the mark would say nothing (D7)
    const ArtSize artSize = small ? ArtSize::Small : o.art;
    grid_.draw(p, t, area, small, int(items_.size()), cursor_, zone_ == Zone::Games, o,
               [&](int i, bool onCursor, GridTile &tile) {
                   const GameInfo &g = items_[size_t(i)];
                   tile.label = g.title;
                   tile.sublabel = getSystemName(g.systemName, true);
                   tile.favorite = g.favorite;
                   tile.art = library_.gameArt(g.ref, artSize, onCursor);
                   return true;
               });
}

void PlaylistView::drawList(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    ListDetail::Options o;
    o.sliding = view_ == ViewMode::Sliding;
    o.favoriteMark = !isFavorites();
    list_.draw(p, t, area, int(items_.size()), cursor_, zone_ == Zone::Games, o,
               [&](int i, GameInfo &g) {
                   if (i < 0 || i >= int(items_.size())) return false;
                   g = items_[size_t(i)];
                   return true;
               });
}

}  // namespace patsgui
