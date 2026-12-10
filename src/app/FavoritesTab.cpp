// Favorites tab: the built-in Favorites playlist as a game list (PlaylistView). The Favorites tab can be hidden in Settings -> Interface -> Tabs.

#include "app/PlaylistView.h"

namespace patsgui {
namespace {

class FavoritesTab : public PlaylistView {
public:
    explicit FavoritesTab(Services &s) : PlaylistView(s, kFavoritesList) {}
};

void strings(ui::Catalog &c) {
    c.set("favorites.empty.title", "No favorites yet");
    c.set("favorites.empty.why", "You have not marked any game as a favorite.");
    c.set("favorites.empty.next", "Hold the favorite button for 2 seconds on a game and choose Favorites.");
    c.set("favorites.nomatch.title", "No favorites found");
    c.set("favorites.nomatch.why", "No favorite matches \xE2\x80\x9C{1}\xE2\x80\x9D.");
    c.set("playlist.recent", "Recently played");
    c.set("playlist.recent.empty.title", "Nothing played yet");
    c.set("playlist.recent.empty.why", "Games you start are listed here, newest first.");
    c.set("playlist.recent.empty.next", "Start a game and it will appear here.");
    c.set("playlist.empty.title", "This playlist is empty");
    c.set("playlist.empty.why", "{1} has no games yet.");
    c.set("playlist.empty.next", "Hold the favorite button for 2 seconds on a game and choose {1}.");
}

}  // namespace
PATSGUI_REGISTER_TAB(Tab::Favorites, FavoritesTab, strings);
}  // namespace patsgui
