#include "app/settings/mister/MisterPages.h"

namespace patsgui {
namespace mister {

void registerMisterPageStrings(ui::Catalog &c) {
    registerOptionStrings(c);
    registerDisplayWizardStrings(c);
    registerKeepStrings(c);
    registerWarningStrings(c);

    // values
    c.set("settings.mister.value.on", "On");
    c.set("settings.mister.value.off", "Off");
    c.set("settings.mister.value.default", "Default ({1})");
    c.set("settings.mister.value.custom", "Custom: {1}");
    c.set("settings.mister.value.notset", "Not set");
    c.set("settings.mister.value.backtodefault", "Back to default ({1})");
    c.set("settings.mister.changed", "Changed");
    c.set("settings.mister.table.setting", "Setting");
    c.set("settings.mister.table.value", "Value");
    c.set("settings.mister.table.default", "Default");
    c.set("settings.mister.table.global", "Global");
    c.set("settings.mister.table.state", "State");
    c.set("settings.mister.table.chip.default", "default");
    c.set("settings.mister.table.chip.global", "global");
    c.set("settings.mister.table.counts", "{1} settings  ·  {2} set by you  ·  {3} changed");
    c.set("settings.mister.table.counts.one", "1 setting  ·  {2} set by you  ·  {3} changed");
    c.set("settings.mister.row.default", "Not in {1}: the default applies");
    c.set("settings.mister.row.global", "Not in {1}: the global setting applies");
    c.set("settings.mister.row.set", "Set in {1}");
    c.set("settings.mister.row.pending", "Changed, not saved yet");
    c.set("settings.mister.risky", "A wrong value can leave the screen black; you can undo it after the restart.");

    c.set("settings.mister.readfailed.title", "MiSTer.ini");
    c.set("settings.mister.readfailed.body", "MiSTer.ini could not be read, so nothing can be shown or changed.");
    c.set("settings.mister.readfailed.next", "Check the SD card, then open this again.");

    // all settings
    c.set("settings.mister.all.title", "All settings");
    c.set("settings.mister.count.one", "1 setting");
    c.set("settings.mister.count.many", "{1} settings");
    c.set("settings.mister.count.changed", "{1} changed");
    c.set("settings.mister.hint.change", "Change");
    c.set("settings.mister.scope.global", "Global MiSTer settings");
    c.set("settings.mister.scope.global.detail", "For every core, unless a core has its own.");
    c.set("settings.mister.scope.core", "Settings for one core");
    c.set("settings.mister.scope.core.detail", "Only for the core you choose. They replace the global settings for that core.");
    c.set("settings.mister.cores.title", "Choose a core");
    c.set("settings.mister.cores.kind.title", "Which cores?");
    c.set("settings.mister.cores.console", "Console cores");
    c.set("settings.mister.cores.console.detail", "Consoles, computers and handhelds");
    c.set("settings.mister.cores.arcade", "Arcade cores");
    c.set("settings.mister.cores.arcade.detail", "All arcade games, or those on a vertical screen");
    c.set("settings.mister.cores.arcade.all", "All arcade games");
    c.set("settings.mister.cores.arcade.vertical", "Vertical arcade games");
    c.set("settings.mister.cores.count.one", "1 core");
    c.set("settings.mister.cores.count.many", "{1} cores");
    c.set("settings.mister.cores.console.title", "Console cores");
    c.set("settings.mister.cores.arcade.title", "Arcade cores");
    c.set("settings.mister.cores.none", "Uses the global settings");
    c.set("settings.mister.cores.own.one", "1 setting of its own");
    c.set("settings.mister.cores.own.many", "{1} settings of its own");
    c.set("settings.mister.cores.notinstalled", "Core not found");
    c.set("settings.mister.core.title", "Settings for {1}");
    c.set("settings.mister.core.titled", "{1} ({2})");
    c.set("settings.mister.value.global", "Global ({1})");
    c.set("settings.mister.value.backtoglobal", "Back to global");
    c.set("settings.mister.review.incore", "{1} ({2})");
    c.set("settings.mister.hint.review", "Review");
    c.set("settings.mister.review.button", "Review ({1})");
    c.set("settings.mister.number.range", "A whole number from {1} to {2}.");
    c.set("settings.mister.number.invalid", "Enter a number inside the range.");
    c.set("settings.mister.number.invalidtitle", "Check your entry");
    c.set("settings.mister.number.change", "Enter a number");

    // review, save, restart
    c.set("settings.mister.review.title", "Check the changes");
    c.set("settings.mister.review.headline", "These settings change. Nothing is saved yet.");
    c.set("settings.mister.review.note", "A backup of MiSTer.ini is made first. After the restart you have 30 seconds to keep the changes.");
    c.set("settings.mister.review.risky", "Picture");
    c.set("settings.mister.review.none.headline", "Nothing to change");
    c.set("settings.mister.review.none.body", "These answers match what is set now.");
    c.set("settings.mister.hint.save", "Save");
    c.set("settings.mister.hint.undoone", "Undo this change");
    c.set("settings.mister.hint.undoall", "Undo all");
    c.set("settings.mister.hint.restart", "Restart now");
    c.set("settings.mister.hint.later", "Later");
    c.set("settings.mister.saved.title", "Saved");
    c.set("settings.mister.saved.toast", "Settings saved");
    c.set("settings.mister.saved.headline", "Restart the MiSTer to use them.");
    c.set("settings.mister.saved.body1", "After the restart you have 30 seconds to look at the picture.");
    c.set("settings.mister.saved.body2", "Press A to keep the changes. Do nothing, and the old settings come back.");
    c.set("settings.mister.saved.body3", "Choose Later and the 30 seconds start at the next restart.");
    c.set("settings.mister.savefailed.headline", "Could not save the settings");
    c.set("settings.mister.savefailed.changed", "Nothing was changed. MiSTer.ini is as it was.");
    c.set("settings.mister.savefailed.next", "Check that the SD card is not full or write-protected, then try again.");
    c.set("settings.mister.restartfailed.headline", "Could not restart MiSTer");
    c.set("settings.mister.restartfailed.changed", "The settings are saved. MiSTer is still running.");
    c.set("settings.mister.restartfailed.next", "Try again, or restart MiSTer from its own menu.");
}

}  // namespace mister
}  // namespace patsgui
