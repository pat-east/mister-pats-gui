#pragma once

// The icons a playlist can have: a curated set of Bootstrap Icons (plus our own boxing-glove, assets/bootstrap-icons/boxing-glove.svg) (the full set of 2000+ cannot be searched with a controller), shown as a
// scrolling grid of 8 columns by the playlist editor (docs: _vnext/vnext.md, "Game playlists"). The built-in lists have fixed icons.

#include <string>

namespace patsgui {

constexpr int kPlaylistIconCount = 216;   // 27 rows of 8; the editor shows six and scrolls
constexpr int kPlaylistIconColumns = 8;
constexpr int kPlaylistIconVisibleRows = 6;   // the editor shows this many rows at a time and scrolls
constexpr const char *kDefaultPlaylistIcon = "images";
constexpr const char *kFavoritesIcon = "star";
constexpr const char *kRecentIcon = "clock-history";
// Playlist names: 1 to this many characters (the store, device/Playlists.h, enforces the same).
constexpr size_t kPlaylistNameMax = 32;

// The icon names in grid order (row by row); the first is the default.
const char *const *playlistIcons();
// Index of `name` in the set, or -1.
int playlistIconIndex(const std::string &name);

}  // namespace patsgui
