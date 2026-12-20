#pragma once

// The refresh signal: after the API changed data the menu GUI shows (a playlist, a favorite, the game list), the service touches this file and the GUI,
// which looks at it a few times a second, reads its lists again and redraws. One counter, no topics: the GUI reloads the small files (favorites,
// playlists, history) and asks the game list to be shown again, which is cheap.

#include <string>

namespace api {

void touchRefresh(const std::string &dir);
// True once per change; `seen` is the GUI's memory of the last value (start it empty: the first call only records the state).
bool refreshChanged(const std::string &dir, std::string &seen);

}  // namespace api
