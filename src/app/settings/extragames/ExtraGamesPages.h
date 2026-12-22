#pragma once

// Settings -> Library -> Extra games: the list of games the official updates do not include, built like the Arcade game status table
// (flags per column, a Status in words, hints that follow the selected row), with Details (Y), the install / update / take-over / remove
// dialogs and their progress and result pages. Pure UI over ExtraGamesService. Mockups: _vnext/mockups/extra-cores/.
//
//   A  the row's main action: Install, Use these files, Update, Replace, Play, or Details when the game still needs files
//   Y  Details: what the game needs, where each file goes, what was found
//   X  Remove (a game this GUI installed)
//   B  Back

#include <string>
#include <vector>

#include "app/settings/ExtraGamesService.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace extragames {

// Shown while Extra Cores are being tested on the owner's device. False holds the row back from a release; decide before the release package.
constexpr bool kShownInSettings = false;

void openExtraGames(ExtraGamesService &svc, PageStack &pages);   // A on "Extra games"

// The pages the host runner can open directly (`--page <id>`), and the code path that opens them.
std::vector<std::string> pageIds();
bool openPage(ExtraGamesService &svc, PageStack &pages, const std::string &id);

// Registers every text of these pages (settings.extragames.*).
void registerStrings(ui::Catalog &c);

}  // namespace extragames
}  // namespace patsgui
