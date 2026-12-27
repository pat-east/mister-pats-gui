#pragma once

// Host side of the Developer service: implements src/app/settings/DeveloperService.h on top of the Classic objects.
//   Classic source: src/legacy/SettingsScreen.cpp buildRows() Developer rows; src/host/App.cpp openWireframes()
//   Needs: Context::settingsHost.openWireframes (App::openWireframes). Classic's "MiSTer Pats GUI" row is not ported.

#include "app/settings/DeveloperService.h"
#include "bridge/settings/AdapterEnv.h"

class AppDeveloperSettings : public patsgui::DeveloperService {
public:
    explicit AppDeveloperSettings(const AdapterEnv &env);

    bool available() const override;
    bool developmentBuild() const override;
    bool developerMode() const override { return developerMode_; }
    void enableDeveloperMode() override;
    void disableDeveloperMode() override;
    void openWireframes() override;
    bool useSqlite() const override { return useSqlite_; }
    void setUseSqlite(bool on) override;

private:
    AdapterEnv env_;
    bool developerMode_ = false;   // the marker file exists
    bool useSqlite_ = false;      // the switch file exists
};
