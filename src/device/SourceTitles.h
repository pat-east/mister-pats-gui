#pragma once

#include <functional>
#include <string>
#include <vector>

#include "BaseGameLibrary.h"

// The titles of the games of a system when the user puts a source above the file name (docs/CURATION.md, 12.3). With "File name" on top,
// which is the default, nothing is read and nothing changes. A name the user gave always wins.
namespace sourcetitles {

// A source is asked for a title: the file name does not come first.
bool wanted();

// Renames `games` of the system `systemKey` (its database key). `named` tells that the user gave a game its name. True when a name changed.
bool apply(const std::string &systemKey, std::vector<Game> &games, bool organizeVersions, const std::function<bool(const Game &)> &named);

}  // namespace sourcetitles
