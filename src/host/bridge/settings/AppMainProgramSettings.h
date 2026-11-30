#pragma once

// Host side of the MiSTer Main service (src/app/settings/MainProgramService.h). New in 0.9.1; no Classic code to port.
// The check asks GitHub for the newest release (MainBinary::lookupLatest) and hashes the installed MiSTer_gui; the install is
// UpdateInstaller::installMain (update lock, download, hash, ELF/ARM/loader-string checks, .previous, one rename). One worker thread,
// nothing retries by itself.

#include <atomic>
#include <mutex>
#include <thread>

#include "MainBinary.h"
#include "VerifiedDownloader.h"
#include "app/settings/MainProgramService.h"
#include "bridge/settings/AdapterEnv.h"

class AppMainProgramSettings : public patsgui::MainProgramService {
public:
    explicit AppMainProgramSettings(const AdapterEnv &env);
    ~AppMainProgramSettings() override;

    bool available() const override { return true; }
    patsgui::MainProgramState state() const override;
    bool startCheck() override;
    bool startInstall() override;
    void cancel() override;
    void update(float deltaSeconds) override;

private:
    void checkWorker();
    void installWorker(MainBinary::Latest latest);
    void joinFinished();

    AdapterEnv env_;
    mutable std::mutex mutex_;
    patsgui::MainProgramState state_;
    MainBinary::Latest latest_;                 // the last successful check
    VerifiedDownloader downloader_;
    std::thread thread_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> running_{false};
};
