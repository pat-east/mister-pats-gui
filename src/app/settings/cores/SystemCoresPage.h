#pragma once

// Settings -> Cores -> System to core association: every system with games, the core it plays with and that core's version, and A
// to give it another one. Pure UI over Library::systemCores(), coreChoices() and chooseCore() (issue #7).

#include "app/Library.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace cores {

void openSystemCores(Library &library, PageStack &pages);   // A on "System to core association"
void registerStrings(ui::Catalog &c);                         // settings.cores.assoc.*

}  // namespace cores
}  // namespace patsgui
