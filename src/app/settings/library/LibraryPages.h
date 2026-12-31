#pragma once

// The pages of the Library category: the scan and box-art flow (Classic ScanScreen), the Core and MRA updater
// (SettingsScreen::handleCoreUpdater), the ScreenScraper login keyboard. Each opener pushes the first page of a flow
// on the stack; the flow replaces its own pages as Classic's page enum changes. Pure UI over LibraryService.

#include <string>
#include <vector>

#include "app/Library.h"
#include "app/settings/LibraryService.h"
#include "app/settings/SettingsPage.h"

namespace patsgui {
namespace library {

void openScanIntro(LibraryService &svc, PageStack &pages);            // A on "Build game list"   (App::openScan(false))
void openArtworkOffer(LibraryService &svc, PageStack &pages);         // A on "Prepare box art"   (App::openArtwork())
void openGameInfo(LibraryService &svc, PageStack &pages);            // A on "Game info"
void openCoreUpdater(LibraryService &svc, PageStack &pages);          // A on "Core and MRA updates" (openCoreUpdater())
void openGameFolders(LibraryService &svc, PageStack &pages);         // A on "Game folders"
void openPlaylists(Library &library, PageStack &pages);               // A on "Game playlists" (works on the Library, not on LibraryService)
std::unique_ptr<SettingsPage> makeMissingCovers(LibraryService &svc);   // the page itself (the Done page of a box art run hands the flow over to it)
void openMissingCovers(LibraryService &svc, PageStack &pages);        // A on "Missing box art"
void openArtworkRun(LibraryService &svc, PageStack &pages);           // the progress and result of a box art run that is already started
void openScrapedVideos(LibraryService &svc, PageStack &pages);       // A on "Scraped videos" (ScreenScraper.fr)
void openAccountEntry(LibraryService &svc, PageStack &pages, bool user);   // A on "User name" / "Password"
void openTheGamesDbKeyEntry(LibraryService &svc, PageStack &pages);       // A on "API key" (and on "TheGamesDB" while no key is set)
// A on a RomM row: `field` is "url", "token", "user" or "password" (and "Status" while the server or the login is missing).
void openRommEntry(LibraryService &svc, PageStack &pages, const std::string &field);

// The pages the host runner can open directly (`--page <id>`), and the code path that opens them.
std::vector<std::string> pageIds();
bool openPage(LibraryService &svc, PageStack &pages, const std::string &id);

// Registers every page text (settings.library.*).
void registerPageStrings(ui::Catalog &c);
void registerScanStrings(ui::Catalog &c);
void registerArtworkStrings(ui::Catalog &c);
void registerGameInfoStrings(ui::Catalog &c);
void registerCoreStrings(ui::Catalog &c);
void registerAccountStrings(ui::Catalog &c);
void registerVideoStrings(ui::Catalog &c);
void registerMissingStrings(ui::Catalog &c);
void registerPlaylistsStrings(ui::Catalog &c);
void registerGameFoldersStrings(ui::Catalog &c);

}  // namespace library
}  // namespace patsgui
