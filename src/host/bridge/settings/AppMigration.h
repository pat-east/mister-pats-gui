#pragma once

// Host side of the library update (src/app/settings/MigrationService.h): the import runs on a thread of its own; when it is through, the GUI
// changes to the database side without a restart.
//   Needs: Context::library, favorites, history, playlists, settingsHost.reloadLibrary.

#include <atomic>
#include <thread>

#include "app/settings/MigrationService.h"
#include "bridge/settings/AdapterEnv.h"

class AppMigration : public patsgui::MigrationService {
public:
    explicit AppMigration(const AdapterEnv &env) : env_(env) {}
    ~AppMigration() override { if (worker_.joinable()) worker_.join(); }

    bool available() const override { return true; }
    patsgui::MigrationPlan plan() const override;
    void start() override;
    State update() override;
    float progress() const override { return float(permille_) / 1000.0f; }

private:
    AdapterEnv env_;
    std::thread worker_;
    std::atomic<int> result_{0};   // 0: running, 1: done, -1: failed
    std::atomic<int> permille_{0};
    State state_ = State::Idle;
    mutable patsgui::MigrationPlan plan_;
};
