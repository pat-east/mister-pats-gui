#pragma once

// The pages of Settings -> MiSTer. All of them work on one shared mister::State (what is in MiSTer.ini, what is staged).
//   Set up display   DisplayWizard.cpp   a wizard: your screen, then the questions that fit it, then the check
//   All settings     AllSettings.cpp     groups -> a group's settings -> one setting's values (choice pages)
//   Review and save  SaveFlow.cpp        the check (old -> new), save, "restart now?"; also the last pages of the wizard
//   Keep or undo     KeepFlow.cpp        after a restart with unconfirmed changes: 30 seconds, then the old file comes back
// Mockups: _vnext/mockups/mister-settings/. Compact displays (CRT 480p / 240p) use the same pages; the wizard frame and the lists scale.

#include <functional>
#include <memory>
#include <string>

#include "app/settings/SettingsCategory.h"
#include "app/settings/WizardFlowPage.h"
#include "app/settings/mister/MisterState.h"

namespace patsgui {
namespace mister {

// What a section is called on screen: the arcade sections of MiSTer.ini ([arcade] for every arcade core, [arcade_vertical] for games on a
// vertical screen, src: Main_MiSTer cfg.cpp) get a plain name; a core is its own name.
inline std::string sectionLabel(const std::string &section) {
    if (section == "arcade") return ui::Catalog::get().tr("settings.mister.cores.arcade.all");
    if (section == "arcade_vertical") return ui::Catalog::get().tr("settings.mister.cores.arcade.vertical");
    return section;
}

using StatePtr = std::shared_ptr<State>;

// The warning that comes first in Set up display and All settings (asked every time; Warning.cpp). `makeWarningPage` is its page, `onConfirm` runs on A;
// `openWarningThen` shows it alone and then hands over to the page `next` makes.
std::unique_ptr<ui::FnPage> makeWarningPage(std::function<void(ui::Wizard &)> onConfirm);
void openWarningThen(PageStack &pages, std::function<std::unique_ptr<SettingsPage>()> next);

void openDisplayWizard(const StatePtr &state, PageStack &pages);
void openAllSettings(const StatePtr &state, PageStack &pages);
std::unique_ptr<SettingsPage> makeGroupsPage(const StatePtr &state);   // the global groups
std::unique_ptr<SettingsPage> makeAllSettingsStart(const StatePtr &state);   // global or one core, then the groups
void openReviewFlow(const StatePtr &state, PageStack &pages);
// The review, save and restart pages of a flow, from page id kReviewFirst on. `retryFrom` is where "Try again" goes on a failed save
// (the review itself). The wizard ends in kReviewFirst.
constexpr ui::PageId kReviewFirst = 100;
void addSavePages(WizardFlowPage &flow, const StatePtr &state);

// The 30 seconds after a restart (opened by MisterSettings when the service reports a check) and the note after an undo.
void openKeepFlow(MisterService &service, PageStack &pages);
void openUndoneNotice(PageStack &pages);

// A page for the host runner (`--page mister/<id>`), "" is the first page of the flow.
bool openMisterStepForTest(const StatePtr &state, PageStack &pages, const std::string &id);

void registerMisterPageStrings(ui::Catalog &c);
void registerDisplayWizardStrings(ui::Catalog &c);   // DisplayWizard.cpp
void registerKeepStrings(ui::Catalog &c);            // KeepFlow.cpp
void registerWarningStrings(ui::Catalog &c);         // Warning.cpp

}  // namespace mister
}  // namespace patsgui
