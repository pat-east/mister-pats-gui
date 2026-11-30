#pragma once

// RetroAchievements category (0.9.1, new: no Classic counterpart). Rows: the on/off switch, the account (sign-in and
// sign-out) and the cores. The service is RetroAchievementsService; its host side is src/legacy/bridge/settings/
// AppRetroAchievementsSettings. Plan and decisions: _vnext/RETROACHIEVEMENTS.md.

#include "app/settings/MainProgramService.h"
#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SettingsCategory.h"

namespace patsgui {

class RetroAchievementsSettings : public SettingsCategory {
public:
    const char *id() const override { return "retroachievements"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    int current(const std::string &rowId) const override;
    void changed(const std::string &rowId, int value) override;
    bool activate(const std::string &rowId, PageStack &pages) override;
    bool update(float deltaSeconds) override;
    void onShow() override;
    std::vector<std::string> pageIds() const override { return {"signin", "signout", "cores"}; }
    bool openPage(const std::string &pageId, PageStack &pages) override;

private:
    RetroAchievementsService *service() const { return attached() ? usable(env().services.retroAchievementsService) : nullptr; }

    MainProgramState::Phase lastMainPhase_ = MainProgramState::Phase::Idle;
    bool signedIn_ = false;   // the last poll; the Sign out row is shown while it is true
};

}  // namespace patsgui
