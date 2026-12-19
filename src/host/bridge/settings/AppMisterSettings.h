#pragma once

// Host side of the MiSTer service: implements src/app/settings/MisterService.h on MiSTer.ini (src/device/MisterIni, IniEdit, IniGuard).
//   The keep-or-undo step: save() writes MiSTer.ini with a backup and keeps a copy of the old file (IniGuard::arm); after the restart
//   check() counts the 30 seconds, undo() puts the old file back; a detached shell script is the fallback when this GUI cannot (crash, hang).
//   Needs: Context::settingsHost.rebootMister.

#include <chrono>
#include <string>

#include "IniGuard.h"
#include "app/settings/MisterService.h"
#include "bridge/settings/AdapterEnv.h"

class AppMisterSettings : public patsgui::MisterService {
public:
    explicit AppMisterSettings(const AdapterEnv &env);

    bool available() const override;
    bool readSettings(std::map<std::string, std::string> &values, std::set<std::string> &known, std::string &error) override;
    bool readSection(const std::string &section, std::map<std::string, std::string> &values, std::string &error) override;
    std::vector<CoreSection> coreSections() override;
    bool save(const std::vector<patsgui::SettingChange> &changes, std::string &error) override;
    bool restart(std::string &error) override;
    Check check() override;
    void keep() override;
    bool undo(std::string &error) override;
    bool takeUndoneNotice() override;

private:
    void startWatchdog();
    std::vector<std::string> changedKeys() const;

    AdapterEnv env_;
    IniGuard guard_;
    bool statusRead_ = false;
    bool confirming_ = false;
    int startSeconds_ = 0;
    std::chrono::steady_clock::time_point startedAt_;
    bool watchdogStarted_ = false;
    std::vector<std::string> changedKeys_;   // read once with the status, not every frame
};
