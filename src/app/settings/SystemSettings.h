#pragma once

// System category: disc drive and cores, info, clock, time zone, screensaver, backup, icons, Wi-Fi, reboot, changelog.
// Table, behavior and pages of this category only; see src/app/settings/PORTING.md. Classic source:
// src/legacy/SettingsScreen.cpp buildRows() (System rows), facts(), renderInfo(), renderDiscDriveSettings(), renderDiscCoreInstallConfirmation(), startWifiSetup()/handleWifiFlow()/renderWifiFlow(), handleTimeZoneChooser()/renderTimeZoneChooser(), renderChangelog(); src/host/App.cpp (rebootMister, startMisterCore, startAssetDownload, the backup report).
// The small flows (time zone, backup, icons, Disc cores, reboot) are in system/*Flow.cpp (SystemFlows.h).
// The Wi-Fi flow is in system/WifiFlow.*.

#include "app/settings/MisterSettings.h"
#include "app/settings/SettingsCategory.h"

namespace patsgui {

class SystemSettings : public SettingsCategory {
public:
    const char *id() const override { return "system"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    int current(const std::string &rowId) const override;
    ui::Text valueOf(const VisibleRow &row, const MenuState &state, int current) const override;
    void changed(const std::string &rowId, int value) override;
    bool activate(const std::string &rowId, PageStack &pages) override;
    bool update(float deltaSeconds) override;
    bool background(float deltaSeconds) override;
    bool wantsAttention() const override;
    void onShow() override;
    std::vector<std::string> pageIds() const override;
    bool openPage(const std::string &pageId, PageStack &pages) override;
    // The Disc drive status page; the row is in the Cores category (CoresSettings), the page and its live facts stay here.
    static void openDiscPage(SystemService &service, PageStack &pages);

private:
    SystemService *service() const { return usable(env().services.systemService); }
    bool refresh(bool force);   // copies the service state into MenuState; true when something changed
    void reportBackup(SystemService *s);
    void openInfoPage(PageStack &pages);

    MisterSettings &mister() const;   // Settings -> System -> MiSTer (mister/MisterPages.h), bound to this category's environment on first use
    mutable MisterSettings mister_;
    mutable bool misterBound_ = false;
    std::shared_ptr<bool> backupReporting_ = std::make_shared<bool>(false);   // the backup flow shows its own result
};

}  // namespace patsgui
