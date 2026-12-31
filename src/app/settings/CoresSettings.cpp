#include "app/settings/CoresSettings.h"

#include "app/settings/SettingsCategory.h"
#include "app/settings/SystemSettings.h"
#include "app/settings/cores/SystemCoresPage.h"
#include "app/settings/library/LibraryPages.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace {

bool coreSourceOf(const std::string &rowId, LibraryService::CoreSource &source) {
    if (rowId == "cores.arcade.alternatives") source = LibraryService::CoreSource::Alternatives;
    else if (rowId == "cores.arcade.jtcores") source = LibraryService::CoreSource::JtCores;
    else if (rowId == "cores.arcade.jtmras") source = LibraryService::CoreSource::JtMras;
    else return false;
    return true;
}

using namespace menu;

const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory cores{"cores", "Cores", Cond::Always, {}};
        cores.rows = {
            heading("cores.heading.general", "General"),
            action("library.coreupdates", "Core and MRA updates",
                   "Check and update official Arcade, Console, Computer, Other, Service and Utility cores and Arcade MRAs.",
                   "Classic: modal flow Intro, Checking, List (filters, select), Review, Installing, Result"),
            action("cores.associations", "System to core association",
                   "See which core plays each system, and choose another core for it.",
                   "New: the core of a system, its version and a choice of the installed cores (issue #7)"),
            heading("cores.heading.disc", "Disc"),
            [] {
                // Owner decision (2026-11-23): the row reads "Disc drive status" with the A button, like the other
                // action rows (Classic shows the value "A Status", which the framework cannot draw inside a value).
                MenuRow r = enabledWhen(action("system.disc", "Disc drive status",
                                               "Show the optical drive, disc status and detected PlayStation and Saturn discs.",
                                               "Classic: Disc drive status panel (drive, disc, Physical-Disc package files)"),
                                        Cond::DiscDrive);
                r.disabledValue = "settings.value.noDrive";
                r.reason = "No optical drive is connected.";
                return r;
            }(),
            status("system.disccores", "Install/update Disc cores",
                   "Download the newest Physical Disc package, verify its checksums, back up managed files and MiSTer.ini, then configure only [CD-*]. Open it again during a download to see the progress or cancel.",
                   "Classic: confirmation, then download/verify/install; value is the package state"),
            heading("cores.heading.arcade", "Core - Arcade"),
            toggle("cores.arcade.alternatives", "Alternative cores",
                   "Core and MRA updates also loads the official alternative versions (the .mra files in _Arcade/_alternatives).", false),
            toggle("cores.arcade.jtcores", "JTCORES cores",
                   "Core and MRA updates also loads the Arcade cores by Jotego (JTCORES).", false),
            toggle("cores.arcade.jtmras", "JTCORES MRAs",
                   "Core and MRA updates also loads the .mra files for the JTCORES cores, alternative versions included.", false),
            toggle("cores.arcade.skipverify", "Skip verification",
                   "List every Arcade game without checking its core and ROM files. Some may not start. Applies when the game list is next built.", false),
            action("cores.arcade.clearcache", "Clear MRA cache",
                   "Forget earlier check results, so the next game list build checks every Arcade game again.",
                   "New (issue #10)"),
            heading("cores.heading.c64", "Core - Commodore 64"),
            toggle("cores.c64.autostart", "Load and run automatically",
                   "This will input LOAD\"*\",8,1 and RUN automatically after loading a game.", false),
        };
        return cores;
    }();
    return category;
}

void strings(ui::Catalog &c) {
    registerTable(c, table());
    c.set("settings.cores.arcade.cleared", "MRA cache cleared. Build the game list to check every Arcade game again.");
    c.set("settings.cores.arcade.clearfailed", "The MRA cache could not be cleared.");
    cores::registerStrings(c);
}

}  // namespace

std::vector<VisibleRow> CoresSettings::rows(const MenuState &state) const { return visibleRows(table(), state); }

int CoresSettings::current(const std::string &rowId) const {
    if (rowId == "cores.c64.autostart") {
        if (InterfaceService *s = usable(env().services.interfaceService)) return s->autoStartDisks() ? 1 : 0;
    }
    LibraryService::CoreSource source;
    if (coreSourceOf(rowId, source)) {
        if (LibraryService *s = usable(env().services.libraryService)) return s->coreSource(source) ? 1 : 0;
    }
    if (rowId == "cores.arcade.skipverify") {
        if (LibraryService *s = usable(env().services.libraryService)) return s->skipArcadeVerification() ? 1 : 0;
    }
    return kNoValue;
}

void CoresSettings::changed(const std::string &rowId, int value) {
    LibraryService::CoreSource source;
    if (coreSourceOf(rowId, source)) {
        if (LibraryService *s = usable(env().services.libraryService)) s->setCoreSource(source, value != 0);
    }
    if (rowId == "cores.arcade.skipverify") {
        if (LibraryService *s = usable(env().services.libraryService)) s->setSkipArcadeVerification(value != 0);
    }
    if (rowId == "cores.c64.autostart") {
        if (InterfaceService *s = usable(env().services.interfaceService)) s->setAutoStartDisks(value != 0);
    }
}

bool CoresSettings::activate(const std::string &rowId, PageStack &pages) {
    if (rowId == "cores.associations") { cores::openSystemCores(env().library, pages); return true; }   // works on the Library, no service needed
    if (rowId == "cores.arcade.clearcache") {
        LibraryService *s = usable(env().services.libraryService);
        if (!s) return false;
        pages.toast(ui::Text::key(s->clearMraCache() ? "settings.cores.arcade.cleared" : "settings.cores.arcade.clearfailed"), 6.0f);
        return true;
    }
    if (rowId == "library.coreupdates") {
        LibraryService *s = usable(env().services.libraryService);
        if (!s) return false;
        library::openCoreUpdater(*s, pages);
        return true;
    }
    SystemService *s = usable(env().services.systemService);
    if (!s) return false;
    if (rowId == "system.disc") { SystemSettings::openDiscPage(*s, pages); return true; }
    if (rowId == "system.disccores") { openDiscInstallFlow(*s, pages); return true; }
    return false;
}

bool CoresSettings::openPage(const std::string &pageId, PageStack &pages) {
    if (pageId != "associations") return false;
    cores::openSystemCores(env().library, pages);
    return true;
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(CoresSettings, strings);

}  // namespace patsgui
