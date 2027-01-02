#pragma once

// Game data, Data sources (docs/CURATION.md, 12.3): a table of the kinds of data, and for each a table of its sources in order. A grabs a source, up
// and down move it, A drops it; X switches it off for that kind, Y restores the default. "General" writes one order to every kind.

#include "app/settings/LibraryService.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace library {

void openDataSources(LibraryService &service, PageStack &pages);
void registerSourceStrings(ui::Catalog &c);

}  // namespace library
}  // namespace patsgui
