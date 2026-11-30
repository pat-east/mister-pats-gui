#pragma once

// The pages of the RetroAchievements category (src/app/settings/RetroAchievementsSettings.*): the sign-in, the sign-out
// and the core check/install. Built from the standard pages; each outcome is a result page (AGENTS.md: empty, error and
// success states get their own screens), never a toast alone.

#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace retroachievements {

// User name -> password -> "Signing in" -> result. B on any step leaves; nothing is written before the answer is Done.
void openSignIn(RetroAchievementsService &svc, PageStack &pages);
// A confirmation, then RetroAchievementsService::signOut().
void openSignOut(RetroAchievementsService &svc, PageStack &pages);
// "Checking" -> (nothing to do | confirmation) -> "Installing" -> result.
void openCores(RetroAchievementsService &svc, PageStack &pages);

// The Web API key for the Profile tab: the keyboard (masked), then a toast. Empty removes the key.
void openApiKey(RetroAchievementsService &svc, PageStack &pages);

void registerRaPageStrings(ui::Catalog &c);

}  // namespace retroachievements
}  // namespace patsgui
