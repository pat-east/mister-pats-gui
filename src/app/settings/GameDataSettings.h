#pragma once

// Game data category: what is set up once and then left alone, taken out of Library (it was too full): Game info (the libretro database),
// Organize game-versions, TheGamesDB (API key) and ScreenScraper.fr (account and video previews). It is only another first-level list of the
// same service: values, activation and polling are LibrarySettings's (the row ids stay "library.*"), this class only says which rows it shows.
// The polling (service update, the status texts in the shared MenuState) runs in LibrarySettings::update, which the tab calls every frame.

#include "app/settings/LibrarySettings.h"

namespace patsgui {

class GameDataSettings : public LibrarySettings {
public:
    const char *id() const override { return "gamedata"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    bool update(float) override { return false; }
    std::vector<std::string> pageIds() const override { return {}; }
    bool openPage(const std::string &, PageStack &) override { return false; }
};

}  // namespace patsgui
