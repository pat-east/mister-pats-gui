#pragma once

// Host side of the Extra games service: implements src/app/settings/ExtraGamesService.h on top of src/device/ExtraCoreCatalog,
// ExtraCoreInstaller and ExtraCoreChecks. Everything installs below /media/fat/_Extra (its own cores folder, so the official cores are never
// touched); the state of the games is looked at on a worker thread (hashes, ROM CRCs) and kept; an install or removal is the installer's worker.
//   Needs: Context::launcher (launchArcade), Context::standDown, Context::preview.

#include <atomic>
#include <mutex>
#include <thread>

#include "ExtraCoreInstaller.h"
#include "app/settings/ExtraGamesService.h"
#include "bridge/settings/AdapterEnv.h"

class AppExtraGamesSettings : public patsgui::ExtraGamesService {
public:
    explicit AppExtraGamesSettings(const AdapterEnv &env);
    ~AppExtraGamesSettings() override;

    bool available() const override { return !extracores::builtInCatalog().empty(); }
    void update(float deltaSeconds) override;
    std::vector<patsgui::ExtraGame> games() const override;
    bool checking() const override { return checking_.load(); }
    void refresh() override;
    bool startInstall(const std::string &id, bool replace) override;
    bool startRemove(const std::string &id) override;
    void cancel() override { installer_.cancel(); }
    patsgui::ExtraGamesWork work() const override;
    bool play(const std::string &id, std::string &error) override;

private:
    void inspectAll();   // the worker: every entry's files and game checks, into `games_`

    AdapterEnv env_;
    std::string root_;
    extracores::ExtraCoreInstaller installer_;
    mutable std::mutex mutex_;
    std::vector<patsgui::ExtraGame> games_;
    std::atomic<bool> checking_{false};
    std::atomic<bool> stop_{false};
    bool wasBusy_ = false;
    std::atomic<bool> libraryChanged_{false};   // the checker updated the saved game list: the UI thread reloads the library
    std::thread checker_;
    bool skipVerification_ = false;
};
