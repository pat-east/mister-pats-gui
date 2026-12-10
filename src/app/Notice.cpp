#include "app/Notice.h"

namespace patsgui {

void noteFavorite(Notice *sink, const std::string &title, bool nowFavorite) {
    notice(sink, ui::Text::data(ui::format(nowFavorite ? "note.favorite.added" : "note.favorite.removed", {title})));
}

void noteRemovedRecent(Notice *sink, const std::string &title) {
    notice(sink, ui::Text::data(ui::format("note.recent.removed", {title})));
}

void notePlaylistAdded(Notice *sink, const std::string &title, const std::string &list) {
    notice(sink, ui::Text::data(ui::format("note.playlist.added", {title, list})));
}

void notePlaylistRemoved(Notice *sink, const std::string &title, const std::string &list) {
    notice(sink, ui::Text::data(ui::format("note.playlist.removed", {title, list})));
}

void notePlaylistAlready(Notice *sink, const std::string &title, const std::string &list) {
    notice(sink, ui::Text::data(ui::format("note.playlist.already", {title, list})), ui::Tone::Neutral);
}

void notePlaylistFailed(Notice *sink, const std::string &list) {
    notice(sink, ui::Text::data(ui::format("note.playlist.failed", {std::string(), list})), ui::Tone::Warning);
}

}  // namespace patsgui
