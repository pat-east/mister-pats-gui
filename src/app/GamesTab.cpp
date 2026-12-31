#include "app/GamesTab.h"
#include "app/SystemNames.h"

#include <algorithm>

#include "app/GridPage.h"
#include "app/EmptyPages.h"
#include "app/Hints.h"
#include "app/LetterJump.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/TabRow.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

using ui::Text;

void strings(ui::Catalog &c) {
    c.set("games.scope.all", "All games");
    GameFilterView::registerStrings(c);
    FolderList::registerStrings(c);
    c.set("filter.mark", "Filter: {1}");
    c.set("games.empty.filter.title", "No games match");
    c.set("games.empty.filter.why", "No game has all the values of the filter.");
    c.set("games.empty.filter.next", "Press X to change the filter.");


    c.set("games.empty.nosystems.title", "No games yet");
    c.set("games.empty.nosystems.why", "No games are indexed yet.");
    c.set("games.empty.nosystems.next", "Open Settings, then Library, and choose Build game list.");
    c.set("games.empty.none.title", "No games here yet");
    c.set("games.empty.none.why", "No games were found for {1}.");
    c.set("games.empty.none.next", "Add games to its folder, then build the game list in Settings.");


}

}  // namespace

GamesTab::GamesTab(Services &services) : GameTab(services) {}

// ---------------------------------------------------------------- data

void GamesTab::readSystem() {
    systemName_ = getSystemName(system_, true);
    if (!system_.empty())
        for (const SystemInfo &s : library_.systems())
            if (s.id == system_) { systemName_ = getSystemName(s.name, true); break; }   // the CRT displays use the short name
    count_ = std::max(0, library_.gameCount(system_));
    revision_ = library_.revision();
    invalidateWindow();
    clampCursor();
}

void GamesTab::setSystem(const SystemId &id) {
    const bool scopeChanged = id.empty() != system_.empty();
    if (id != system_) {
        if (searching()) applySearch(std::string());
        rememberFolder();
        system_ = id;
        readFolders(arcade_ ? std::string() : library_.rememberedFolder(id));
        cursor_ = 0;
        grid_.reset();
        list_.reset();
    }
    if (scopeChanged || arcade_) view_ = viewFromInt(startView(!id.empty()));
    zone_ = Zone::Games;
    readSystem();
}

// The folders of the system, with the one named `key` chosen (all games when it is gone or hidden).
void GamesTab::readFolders(const std::string &key) {
    allFolders_ = arcade_ ? std::vector<GameFolder>() : library_.gameFolders(system_);
    folders_.clear();
    for (const GameFolder &f : allFolders_) if (!f.hidden) folders_.push_back(f);
    folder_ = 0;
    for (size_t i = 0; i < folders_.size(); ++i)
        if (!key.empty() && folders_[i].key == key) folder_ = int(i) + 1;
    if (!arcade_) library_.setGameFolder(system_, folderKey());
}

void GamesTab::chooseFolder(int index) {
    if (index == folder_) return;
    folder_ = index;
    library_.setGameFolder(system_, folderKey());
    cursor_ = 0;
    grid_.reset();
    list_.reset();
    readSystem();
}

// A switch of "Show or hide folders". Hiding the folder that is shown goes back to all games.
void GamesTab::folderSwitched() {
    const GameFolder &changed = folderList_.toggled();
    const std::string before = folderKey();
    library_.setFolderHidden(system_, changed.key, changed.hidden);
    readFolders(before);
    if (folderKey() == before) return;
    rememberFolder();
    cursor_ = 0;
    grid_.reset();
    list_.reset();
    readSystem();
}

void GamesTab::openSystem(const SystemId &system) {
    setSystem(system);
}

void GamesTab::filterChanged() {
    cursor_ = 0;
    grid_.reset();
    list_.reset();
    readSystem();
    ensureZone();
}

void GamesTab::onShow() {
    GameTab::onShow();
    if (!arcade_) library_.setGameFilter(keptFilter_);
    readFolders(allFolders_.empty() ? library_.rememberedFolder(system_) : folderKey());
    view_ = viewFromInt(startView(!system_.empty()));
    readSystem();
    search_.close();
    if (searching()) refreshResults();
    ensureZone();
}

void GamesTab::onHide() {
    GameTab::onHide();
    filter_.close();
    folderList_.close();
    if (!arcade_) {
        rememberFolder();
        library_.setGameFolder(system_, std::string());
        keptFilter_ = library_.gameFilter();
        library_.setGameFilter(GameFilter());
    }
}

void GamesTab::clampCursor() {
    const int n = count();
    cursor_ = n <= 0 ? 0 : std::min(std::max(cursor_, 0), n - 1);
}

void GamesTab::ensureZone() {
    if (count() == 0 && zone_ == Zone::Games) zone_ = Zone::Search;
}

bool GamesTab::update(float dt) {
    GameInfo focused;
    const bool wantPreview = !filter_.isOpen() && !folderList_.isOpen() && listLike(view_) && count() > 0 && infoAt(cursor_, focused);   // no video behind the filter dialog
    bool changed = updateGlue(dt, wantPreview ? focused.ref : GameRef());
    if (searching() && !searchDone_) {
        const size_t before = results_.size();
        refreshResults();
        changed = results_.size() != before || searchDone_;
    }
    if (library_.revision() != revision_) {
        if (!arcade_ && !system_.empty()) {   // the game list may have been built again
            readFolders(allFolders_.empty() ? library_.rememberedFolder(system_) : folderKey());
            if (allFolders_.empty() && zone_ == Zone::Folders) zone_ = Zone::Games;
        }
        revision_ = library_.revision();
        const int n = std::max(0, library_.gameCount(system_));
        if (n != count_) { count_ = n; invalidateWindow(); }
        if (searching() && !searchDone_) refreshResults();
        clampCursor();
        ensureZone();
        changed = true;
    }
    return changed;
}

void GamesTab::ensureWindow(int first, int n) {
    if (searching() || count_ <= 0) return;
    first = std::max(0, first);
    const int end = std::min(count_, first + n);
    if (windowValid_ && first >= windowFirst_ && end <= windowFirst_ + int(window_.size())) return;
    const int margin = std::max(24, n);
    windowFirst_ = std::max(0, first - margin);
    window_ = library_.games(system_, windowFirst_, (end - windowFirst_) + margin);
    windowValid_ = true;
}

bool GamesTab::infoAt(int index, GameInfo &out) const {
    if (searching()) {
        if (index < 0 || index >= int(results_.size())) return false;
        out = results_[size_t(index)];
        return true;
    }
    if (!windowValid_ || index < windowFirst_ || index >= windowFirst_ + int(window_.size())) return false;
    out = window_[size_t(index - windowFirst_)];
    return true;
}

void GamesTab::applySearch(const std::string &query) {
    search_.setQuery(query);
    results_.clear();
    searchDone_ = true;
    searchMore_ = false;
    cursor_ = 0;
    grid_.reset();
    list_.reset();
    search_.run(query.empty() ? SystemId() : system_);
    if (!query.empty()) {
        searchDone_ = false;
        refreshResults();
    }
    focusResults_ = searching();
    zone_ = count() > 0 ? Zone::Games : Zone::Search;
    if (count() > 0) focusResults_ = false;
}

void GamesTab::refreshResults() {
    const SearchState s = search_.results();
    if (s.query != search_.query()) return;   // the answer of an older search
    results_ = s.results;
    searchDone_ = s.done;
    searchMore_ = s.more;
    list_.invalidateDetail();
    clampCursor();
    if (focusResults_ && count() > 0) { zone_ = Zone::Games; focusResults_ = false; }
}

// ---------------------------------------------------------------- actions

void GamesTab::openGameOptions() {
    GameInfo g;
    if (infoAt(cursor_, g)) openOptions(g.ref);
}

bool GamesTab::focusedGame(GameInfo &out) const { return zone_ == Zone::Games && infoAt(cursor_, out); }

void GamesTab::libraryChanged(const GameRef &ref, bool favorite) {
    // Update the cached entries at once (the hints and the next frame read them); the library's
    // answer replaces them when the window is fetched again.
    for (GameInfo &g : window_) if (g.ref.system == ref.system && g.ref.id == ref.id) g.favorite = favorite;
    for (GameInfo &g : results_) if (g.ref.system == ref.system && g.ref.id == ref.id) g.favorite = favorite;
    list_.invalidateDetail();
    revision_ = library_.revision();
}

void GamesTab::jumpTo(int index) {
    cursor_ = std::min(std::max(index, 0), std::max(0, count() - 1));
    if (listLike(view_)) list_.showRowAtTop(); else grid_.showRowAtTop();   // the row of the letter goes to the top
}

// ---------------------------------------------------------------- input

void GamesTab::handleCursorMove(int dx, int dy) {
    if (listLike(view_)) {
        if (dy < 0 && list_.onTop(cursor_)) { zone_ = foldersShown() ? Zone::Folders : Zone::Search; return; }
        cursor_ = list_.move(cursor_, count(), dx, dy);   // a page: the visible rows (D10)
    } else {
        if (dy < 0 && grid_.onTopRow(cursor_)) { zone_ = foldersShown() ? Zone::Folders : Zone::Search; return; }
        cursor_ = grid_.move(cursor_, count(), dx, dy);
    }
}

bool GamesTab::handle(Event event) {
    if (filter_.isOpen()) {
        if (filter_.handle(event)) filterChanged();
        return true;
    }
    if (folderList_.isOpen()) {
        switch (folderList_.handle(event)) {
            case FolderList::Out::Chosen: chooseFolder(folderList_.chosen()); break;
            case FolderList::Out::Toggled: folderSwitched(); break;
            case FolderList::Out::None: break;
        }
        return true;
    }
    ConfirmRemove::Result removal;
    switch (handleOverlay(event, removal)) {
        case Overlay::None: break;
        case Overlay::Used: return true;
        case Overlay::SearchSubmitted: applySearch(search_.query()); return true;
        case Overlay::RemovalConfirmed: applyRemoval(removal); return true;
    }
    ensureZone();
    focusResults_ = false;
    // X opens the filter on the search field only: on a game, X held is the favorite, and one button cannot be both.
    if (event == Event::X && filterAvailable() && zone_ == Zone::Search) { filter_.open(system_); return true; }
    {   // Start brings the cursor to the field, A (or Start on the field) opens the keyboard; B on the field clears the query
        SearchHeader::Out out;
        if (search_.handle(event, zone_ == Zone::Search, out)) {
            if (out == SearchHeader::Out::Cleared) { applySearch(std::string()); zone_ = Zone::Search; }
            if (out == SearchHeader::Out::FocusField) zone_ = Zone::Search;
            return true;
        }
    }
    if (zone_ == Zone::Folders && !foldersShown()) zone_ = count() > 0 ? Zone::Games : Zone::Search;
    if (zone_ == Zone::Folders) {
        const int n = int(folders_.size()) + 1;
        switch (event) {
            case Event::Left: chooseFolder((folder_ + n - 1) % n); return true;
            case Event::Right: chooseFolder((folder_ + 1) % n); return true;
            case Event::Up: rememberFolder(); zone_ = Zone::Search; return true;
            case Event::Down: rememberFolder(); if (count() > 0) zone_ = Zone::Games; return true;
            case Event::Confirm: {
                int total = -1;   // like the counts of the folders: whatever filter is on
                for (const SystemInfo &info : library_.systems()) if (info.id == system_) total = info.gameCount;
                folderList_.open(folders_, std::max(0, total), folder_);
                return true;
            }
            case Event::X: folderList_.openManage(allFolders_, folderKey()); return true;
            default: break;
        }
    }
    switch (event) {
        case Event::Up:
            if (zone_ == Zone::Games) handleCursorMove(0, -1);
            return true;
        case Event::Down:
            if (zone_ == Zone::Search && foldersShown()) zone_ = Zone::Folders;
            else if (zone_ != Zone::Games) { if (count() > 0) zone_ = Zone::Games; }
            else handleCursorMove(0, 1);
            return true;
        case Event::Left:
            if (zone_ == Zone::Games) handleCursorMove(-1, 0);
            return true;
        case Event::Right:
            if (zone_ == Zone::Games) handleCursorMove(1, 0);
            return true;
        case Event::Confirm:
            {   // (A on the search field was taken by the search header)
                GameInfo g;
                if (infoAt(cursor_, g)) play(g.ref);
            }
            return true;
        case Event::Y:
            if (count() == 0) return false;
            view_ = nextView(view_);
            if (!arcade_) library_.setGamesView(!system_.empty(), viewToInt(view_));
            return true;
        case Event::Select:
            if (zone_ == Zone::Games && count() > 0) openGameOptions();   // Classic: Select opens the Game options
            return true;
        case Event::XHold:
            {
                GameInfo g;
                if (zone_ == Zone::Games && infoAt(cursor_, g)) requestToggleFavorite(g);
            }
            return true;
        case Event::LetterPrev:
        case Event::LetterNext:
            if (zone_ == Zone::Games && count() > 1) {
                const int dir = event == Event::LetterNext ? +1 : -1;
                if (searching()) {   // Classic jumps inside the results (GamesScreen::jumpLetter over entries_)
                    const int target = LetterJump::step(results_, cursor_, dir, notice_);
                    if (target != cursor_) jumpTo(target);
                } else {
                    const int target = library_.jumpLetter(system_, cursor_, dir);
                    if (target != cursor_) {
                        jumpTo(target);
                        const std::vector<GameInfo> at = library_.games(system_, cursor_, 1);   // the game the jump landed on
                        if (!at.empty()) LetterJump::announce(notice_, at[0].title);
                    }
                }
            }
            return true;
        default:
            return false;   // Back, TabPrev, TabNext: the shell decides
    }
}

std::vector<ui::Hint> GamesTab::hints() const {
    std::vector<ui::Hint> overlay;
    if (filter_.isOpen()) return filter_.hints();
    if (folderList_.isOpen()) return folderList_.hints();
    if (overlayHints(overlay)) return overlay;
    if (zone_ == Zone::Folders && foldersShown())
        return {ui::hint(ui::HintKey::LeftRight, "folders.hint.change"), ui::hint(ui::HintKey::A, "folders.hint.list", true),
                ui::hint(ui::HintKey::X, "folders.hint.manage", true), ui::hint(ui::HintKey::Start, "hint.search"), ui::hint(ui::HintKey::Y, "hint.view", true)};
    const bool any = count() > 0;
    if (zone_ == Zone::Games && any) {
        GameInfo g;
        hints::Browse b;
        b.list = listLike(view_);
        b.favorite = infoAt(cursor_, g) && g.favorite;
        b.addTo = addToMode();
        b.jump = count() > 1;
        return hints::browseGames(b);
    }
    std::vector<ui::Hint> field = hints::searchField(searching(), any);
    if (filterAvailable()) field.push_back(ui::hint(ui::HintKey::X, "hint.filter", true));
    return field;
}

// ---------------------------------------------------------------- drawing

ui::PageHeaderSpec GamesTab::headerSpec() {
    ui::PageHeaderSpec h;
    // The scope: all games, or the system opened from the Systems tab (also the Arcade tab's system).
    h.title = system_.empty() ? Text::key("games.scope.all") : Text::data(systemName_);
    // The placeholder says what is searched (D14): all games, or the system that is open.
    search_.setPlaceholder(system_.empty() ? Text::key("search.all") : Text::data(ui::format("search.system", {systemName_})));
    search_.fill(h, zone_ == Zone::Search, filterAvailable());
    const int n = count();
    if (n > 0) {
        // More matches than the 500 shown: say so ("500+") instead of presenting it as the total.
        const bool capped = searching() && searchMore_;
        h.info = Text::data((searching() && !searchDone_)
                                ? gridInfoSearching(view_, n, capped)
                                : gridInfo(view_, cursor_ + 1, n, capped));
    }
    // A filter that is on says so next to the position, so it is never forgotten (X on the search field changes it).
    if (library_.gameFilter().active())
        h.info = Text::data((h.info.empty() ? std::string() : h.info.str() + "  \xC2\xB7  ") +
                            ui::format("filter.mark", {GameFilterView::summary(library_.gameFilter())}));
    return h;
}

void GamesTab::drawEmpty(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    ui::EmptyPageSpec page;
    if (!searching() && library_.gameFilter().active()) {
        page = emptyPage("games.empty.filter.title", "games.empty.filter.why", "games.empty.filter.next");
    } else if (searching()) {
        page = searchEmptyPage(searchDone_, search_.query(), system_.empty() ? std::string() : systemName_);
    } else if (system_.empty()) {
        page = emptyPage("games.empty.nosystems.title", "games.empty.nosystems.why", "games.empty.nosystems.next");
    } else {
        page = emptyPage("games.empty.none.title", "games.empty.none.why", "games.empty.none.next");
        page.why = ui::Text::data(ui::format("games.empty.none.why", {systemName_}));
    }
    ui::drawEmptyPage(p, t, area, page);
}

void GamesTab::drawGrid(ui::Painter &p, const ui::Theme &t, const ui::Rect &whole, bool small) {
    GridPage::Options o;
    o.secondLine = system_.empty();   // the system under a title only where the list mixes systems (D6)
    const ArtSize artSize = small ? ArtSize::Small : o.art;
    grid_.draw(p, t, whole, small, count(), cursor_, zone_ == Zone::Games && !search_.typing(), o,
               [&](int i, bool onCursor, GridTile &tile) {
                   GameInfo g;
                   if (!infoAt(i, g)) return false;
                   tile.label = g.title;
                   tile.sublabel = getSystemName(g.systemName, true);
                   tile.favorite = g.favorite;
                   tile.art = library_.gameArt(g.ref, artSize, onCursor);
                   return true;
               },
               [&](int first, int last) { ensureWindow(first, last - first); });
}

void GamesTab::drawListView(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    ListDetail::Options o;
    o.favoriteMark = true;
    o.sliding = view_ == ViewMode::Sliding;
    list_.draw(p, t, area, count(), cursor_, zone_ == Zone::Games, o,
               [&](int i, GameInfo &g) { return infoAt(i, g); },
               [&](int first, int last) { ensureWindow(first, last - first); });
}

void GamesTab::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &c) {
    normalizeView(view_);
    ui::Rect body = ui::drawPageHeader(p, t, c, headerSpec());
    if (foldersShown()) {
        ui::TabRowSpec row;
        for (int i = 0; i <= int(folders_.size()); ++i) row.labels.push_back(Text::data(FolderList::label(folders_, i)));
        row.active = folder_;
        row.focused = zone_ == Zone::Folders;
        const int used = ui::drawTabRow(p, t, body, row) + t.px(16);
        body.y += used;
        body.h -= used;
    }
    if (count() == 0) {
        drawEmpty(p, t, body);
    } else if (listLike(view_)) {
        drawListView(p, t, body);
    } else {
        drawGrid(p, t, body, view_ == ViewMode::Small);
    }
    drawOverlays(p, t);
    filter_.draw(p, t, p.bounds());
    folderList_.draw(p, t, p.bounds());
}

PATSGUI_REGISTER_TAB(Tab::Games, GamesTab, strings);

}  // namespace patsgui
