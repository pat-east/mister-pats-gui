#pragma once

// The body of GET /games/{system}/{game}/achievements, written by the GUI when it answers a call and by the API service from the saved set.

#include <string>

#include "app/settings/RetroAchievementsService.h"
#include "bridge/settings/RaFiles.h"

namespace api { class JsonWriter; }

namespace apigui {

// `j` holds an open object with "phase"; adds the title, the totals and the items.
void writeAchievements(api::JsonWriter &j, const patsgui::RaGameProgress &progress);

// The saved set of the game whose library file is `path` (no network, the ROM is not read). False: none is saved. `fetched`: its age.
bool savedAchievements(const RaFiles::Paths &paths, const std::string &path, std::string &body, long long *fetched = nullptr);

}  // namespace apigui
