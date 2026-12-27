#include "app/GameTab.h"

#include <algorithm>

#include "app/ModalInput.h"
#include "app/PlaylistIcons.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

GameTab::GameTab(Services &services)
    : library_(services.library), notice_(services.notice), options_(services.library), editor_(services.library),
      search_(services.library), list_(services.library) {}

void GameTab::onShow() {
    list_.show();
    options_.show();
}

void GameTab::onHide() {
    list_.hide();
    options_.hide();
    confirm_.close();
    search_.close();
    picker_ = ui::ModalStack();
    editor_.close();
}

bool GameTab::redrawPreview(ui::Painter &p, const ui::Theme &t, ui::Rect &damage) {
    if (options_.isOpen()) return options_.redrawPreview(p, t, damage);   // the dialog's video
    return !search_.typing() && !confirm_.open() && !picker_open() && !editor_.isOpen() && listShowing() && list_.redrawVideo(p, t, damage);
}

std::string GameTab::favoriteKey() const {
    GameInfo g;
    if (overlayOpen() || !focusedGame(g)) return std::string();
    return gameKey(g.ref);
}

GameTab::Overlay GameTab::handleOverlay(Event event, ConfirmRemove::Result &removal) {
    if (options_.isOpen()) return options_.handle(event) ? Overlay::Used : Overlay::None;   // it takes every event while open
    if (search_.typing()) {
        SearchHeader::Out out;
        search_.handle(event, false, out);
        return out == SearchHeader::Out::Submitted ? Overlay::SearchSubmitted : Overlay::Used;
    }
    if (confirm_.open()) return confirm_.handle(event, removal) ? Overlay::RemovalConfirmed : Overlay::Used;
    if (editor_.isOpen()) {
        const PlaylistEditor::Out out = editor_.handle(event);
        if (out == PlaylistEditor::Out::Done) editorDone();
        else if (out == PlaylistEditor::Out::Cancelled && !pickerGame_.ref.empty()) openAddTo(pickerGame_);   // back to the list it came from
        return Overlay::Used;
    }
    if (picker_open()) {
        ui::ModalEvent me;
        if (!toModalEvent(event, me, false)) return Overlay::Used;   // the picker is a list: A selects, Start does not
        const int at = picker_.topSelected();
        if (picker_.handle(me) == ui::ModalResult::Confirmed) pickerChosen(at);
        return Overlay::Used;
    }
    return Overlay::None;
}

bool GameTab::overlayHints(std::vector<ui::Hint> &out) const {
    if (options_.isOpen()) out = options_.hints();
    else if (search_.typing()) out = search_.hints();
    else if (confirm_.open()) out = confirm_.hints();
    else if (editor_.isOpen()) out = editor_.hints();
    else if (picker_open()) out = picker_.hints();
    else return false;
    return true;
}

void GameTab::drawOverlays(ui::Painter &p, const ui::Theme &t) {
    // The shell draws the bottom bar with the overlay's hints above the scrim while locked().
    const ui::Rect all = p.bounds();
    options_.draw(p, t, all);
    if (!search_.typing()) confirm_.draw(p, t, all);
    if (picker_open()) picker_.draw(p, t, all);
    editor_.draw(p, t, all);
    search_.drawDialog(p, t, all);
}

bool GameTab::updateGlue(float deltaSeconds, const GameRef &listFocus) {
    bool changed = options_.update(deltaSeconds);
    // The list's detail panel shows the focused game's video preview; nothing else asks for one while an overlay is open.
    if (list_.update(overlayOpen() ? GameRef() : listFocus, deltaSeconds)) changed = true;   // true while the rows glide
    return changed;
}

void GameTab::play(const GameRef &game) {
    // Started: the host hands the screen to the core. Failed: the host shows the error. Several versions and no
    // recent choice: the Game options open, as in the Classic GUI, and the user picks a version and starts it.
    if (library_.launch(game).status == LaunchStatus::NeedsVersion) options_.open(game);
}

void GameTab::openOptions(const GameRef &game) {
    if (search_.typing() || confirm_.open()) return;
    options_.open(game);
}

void GameTab::requestToggleFavorite(const GameInfo &game) {
    // Hold X always opens "Add to...": Favorites, the user's playlists (if any), Create new playlist... With no playlist yet that is how
    // the feature shows itself (owner 2026-12-10). A on Favorites adds at once; a game already in a list asks before it leaves it.
    openAddTo(game);
}

void GameTab::requestRemoveFromList(const GameInfo &game, const std::string &listId, const std::string &listName) {
    if (listId == kFavoritesList) confirm_.ask(ConfirmRemove::What::Favorite, game);
    else confirm_.askPlaylist(game, listId, listName);
}

// "Add to...": Favorites, then the user's playlists by name (Recently played fills itself, so it is not offered), then "Create new
// playlist...". A check mark says the game is already in a list; choosing that row removes it (after the one removal question).
void GameTab::openAddTo(const GameInfo &game) {
    pickerGame_ = game;
    pickerIds_.clear();
    pickerHas_.clear();
    const std::vector<std::string> have = library_.playlistsWithGame(game.ref);
    std::vector<ui::ModalChoice> choices;
    for (const PlaylistInfo &info : library_.playlists()) {
        if (info.id == kRecentList) continue;
        ui::ModalChoice choice;
        choice.title = ui::Text::data(info.name);
        choice.icon = info.icon;
        const bool in = std::find(have.begin(), have.end(), info.id) != have.end();
        choice.checked = in;
        choices.push_back(choice);
        pickerIds_.push_back(info.id);
        pickerHas_.push_back(in);
    }
    ui::ModalChoice create;
    create.title = ui::Text::key("playlist.add.create");
    create.icon = "plus-lg";
    choices.push_back(create);
    picker_ = ui::ModalStack();
    picker_.push(ui::Modal::choose(ui::Text::data(ui::format("playlist.add.title", {game.title})), std::move(choices)));
}

// The cached entries of the tabs carry the star of Favorites: after a change in another list it must stay what it is.
bool GameTab::inFavorites(const GameRef &ref) {
    const std::vector<std::string> lists = library_.playlistsWithGame(ref);
    return std::find(lists.begin(), lists.end(), std::string(kFavoritesList)) != lists.end();
}

void GameTab::pickerChosen(int index) {
    const GameInfo game = pickerGame_;
    if (index < 0) return;
    if (index >= int(pickerIds_.size())) {   // Create new playlist...
        PlaylistEditor::Spec spec;
        spec.title = ui::Text::key("playlist.new.title");
        spec.button = ui::Text::key("playlist.new.createAndAdd");
        spec.buttonIcon = "plus-lg";
        editor_.open(spec);
        return;
    }
    const std::string &id = pickerIds_[size_t(index)];
    std::string name = id;
    for (const PlaylistInfo &info : library_.playlists())
        if (info.id == id) name = info.name;
    if (pickerHas_[size_t(index)]) { requestRemoveFromList(game, id, name); return; }
    const PlaylistResult r = library_.addToPlaylist(game.ref, id);
    if (r == PlaylistResult::Ok) notePlaylistAdded(notice_, game.title, name);
    else if (r == PlaylistResult::Duplicate) notePlaylistAlready(notice_, game.title, name);
    else notePlaylistFailed(notice_, name);
    libraryChanged(game.ref, inFavorites(game.ref));
}

void GameTab::editorDone() {
    const GameInfo game = pickerGame_;
    std::string id;
    const PlaylistResult made = library_.createPlaylist(editor_.name(), editor_.icon(), id);
    editor_.close();
    if (made != PlaylistResult::Ok) { notePlaylistFailed(notice_, editor_.name()); return; }
    const PlaylistResult added = library_.addToPlaylist(game.ref, id);
    if (added == PlaylistResult::Ok) notePlaylistAdded(notice_, game.title, editor_.name());
    else notePlaylistFailed(notice_, editor_.name());
    libraryChanged(game.ref, inFavorites(game.ref));
}

void GameTab::askRemoveRecent(const GameInfo &game) { confirm_.ask(ConfirmRemove::What::Recent, game); }

void GameTab::applyRemoval(const ConfirmRemove::Result &removal) {
    if (removal.what == ConfirmRemove::What::Favorite) {
        const bool now = library_.toggleFavorite(removal.game);
        noteFavorite(notice_, removal.title, now);
        libraryChanged(removal.game, now);
    } else if (removal.what == ConfirmRemove::What::Playlist) {
        const PlaylistResult r = library_.removeFromPlaylist(removal.game, removal.list);
        if (r == PlaylistResult::Ok) notePlaylistRemoved(notice_, removal.title, removal.listName);
        else notePlaylistFailed(notice_, removal.listName);
        libraryChanged(removal.game, inFavorites(removal.game));   // another list changed: the star of the game stays as it is
    } else {
        library_.removeRecent(removal.game);
        noteRemovedRecent(notice_, removal.title);
        libraryChanged(removal.game, false);
    }
}

}  // namespace patsgui
