#pragma once

// Settings -> System -> MiSTer: the settings of MiSTer.ini, in plain words. Two ways in: the wizard "Set up display" and the list "All settings".
// Not a category of its own: SystemSettings owns one of these, shows its rows under the heading "MiSTer" and forwards update() and the rest.
// Every change is staged, checked, saved with a backup, and after the restart kept or undone within 30 seconds. See
// src/app/settings/mister/MisterPages.h for the pages, docs/MISTER-SETTINGS.md for the behavior.

#include "app/settings/SettingsCategory.h"
#include "app/settings/mister/MisterPages.h"

namespace patsgui {

class MisterSettings : public SettingsCategory {
public:
    const char *id() const override { return "mister"; }
    std::vector<VisibleRow> rows(const MenuState &) const override { return {}; }
    static void registerStrings(ui::Catalog &c);
    void bind(SettingsEnv &env) { attach(env); }
    bool hasChanges() const { return state_ && state_->changeCount() > 0; }   // the row "Review and save" shows only then
    bool activate(const std::string &rowId, PageStack &pages) override;
    bool update(float deltaSeconds) override;
    bool background(float deltaSeconds) override;
    bool wantsAttention() const override;
    void onShow() override;
    std::vector<std::string> pageIds() const override { return {"display", "all", "review", "keep", "undone"}; }
    bool openPage(const std::string &pageId, PageStack &pages) override;

private:
    MisterService *service() const;
    mister::StatePtr prepare(PageStack &pages);   // reads MiSTer.ini; a failure opens an error page and returns null
    void pollCheck();

    mister::StatePtr state_;
    bool checkPolled_ = false, pendingKeep_ = false, pendingNotice_ = false;
    size_t shownChanges_ = size_t(-1);
    int shownOffered_ = -1;
};

}  // namespace patsgui
