#pragma once

// Settings -> System -> MiSTer Main: check, confirm, install, result. Standard pages only (Progress, Confirm, Result).

#include "app/settings/MainProgramService.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace mainprogram {

void openMainProgram(MainProgramService &svc, PageStack &pages);
void registerMainProgramStrings(ui::Catalog &c);
// The row's value text for a state ("Up to date", ...).
std::string valueText(const MainProgramState &state);

}  // namespace mainprogram
}  // namespace patsgui
