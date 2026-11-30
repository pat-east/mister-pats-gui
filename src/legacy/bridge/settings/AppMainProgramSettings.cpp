#include "bridge/settings/AppMainProgramSettings.h"

#include <algorithm>

#include "UpdateInstaller.h"

using patsgui::MainProgramState;
using Phase = patsgui::MainProgramState::Phase;

namespace {
constexpr float kExpectedBytes = 3.5f * 1024.0f * 1024.0f;   // the Main is about 3 MB; the bar is an estimate, capped below 100 %
}

AppMainProgramSettings::AppMainProgramSettings(const AdapterEnv &env) : env_(env) {}

AppMainProgramSettings::~AppMainProgramSettings() {
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
}

MainProgramState AppMainProgramSettings::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void AppMainProgramSettings::joinFinished() {
    if (!running_ && thread_.joinable()) thread_.join();
}

void AppMainProgramSettings::update(float) { joinFinished(); }

bool AppMainProgramSettings::startCheck() {
    joinFinished();
    if (running_) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const bool restart = state_.restartRequired;
    state_ = MainProgramState();
    state_.restartRequired = restart;
    state_.phase = Phase::Checking;
    cancel_ = false;
    running_ = true;
    thread_ = std::thread([this]() { checkWorker(); });
    return true;
}

void AppMainProgramSettings::checkWorker() {
    MainBinary::Paths paths;
    MainBinary::Latest latest;
    std::string error;
    const bool found = MainBinary::lookupLatest(paths, downloader_, cancel_, latest, error);
    MainBinary::Compare compare = MainBinary::Compare::Unreadable;
    if (found && !cancel_) compare = MainBinary::compare(paths, latest.mainHash, error, &cancel_);

    std::lock_guard<std::mutex> lock(mutex_);
    if (cancel_) {
        const bool restart = state_.restartRequired;
        state_ = MainProgramState();
        state_.restartRequired = restart;
    } else if (!found || compare == MainBinary::Compare::Unreadable) {
        state_.phase = Phase::Failed;
        state_.message = found ? "The installed MiSTer Main could not be read." : "The newest release could not be checked.";
        state_.detail = error;
    } else {
        latest_ = latest;
        state_.latestTag = latest.tag;
        state_.phase = compare == MainBinary::Compare::Same ? Phase::Current : Phase::Available;   // Missing counts as Different
    }
    running_ = false;
}

bool AppMainProgramSettings::startInstall() {
    joinFinished();
    if (running_) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.phase != Phase::Available || latest_.mainHash.empty()) return false;
    state_.phase = Phase::Installing;
    state_.fraction = 0.0f;
    cancel_ = false;
    running_ = true;
    const MainBinary::Latest latest = latest_;
    thread_ = std::thread([this, latest]() { installWorker(latest); });
    return true;
}

void AppMainProgramSettings::installWorker(MainBinary::Latest latest) {
    UpdateInstaller installer;
    const MainBinary::Result done = installer.installMain(latest.tag, latest.mainHash, downloader_, cancel_, [this](uint64_t bytes) {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.fraction = std::min(0.95f, float(bytes) / kExpectedBytes);
    });
    std::lock_guard<std::mutex> lock(mutex_);
    switch (done.code) {
        case MainBinary::Result::Code::Installed:
            state_.phase = Phase::Done;
            state_.installedNow = true;
            state_.restartRequired = true;
            state_.fraction = 1.0f;
            break;
        case MainBinary::Result::Code::AlreadyCurrent:
            state_.phase = Phase::Done;
            state_.installedNow = false;
            break;
        case MainBinary::Result::Code::Cancelled:
            state_.phase = Phase::Available;   // stopped: nothing changed
            break;
        case MainBinary::Result::Code::Failed:
            state_.phase = Phase::Failed;
            state_.message = done.message;
            state_.detail = done.detail;
            break;
    }
    running_ = false;
}

void AppMainProgramSettings::cancel() {
    cancel_ = true;
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.phase == Phase::Checking) {
        const bool restart = state_.restartRequired;
        state_ = MainProgramState();
        state_.restartRequired = restart;
    }
    // An install stops at the next safe point and returns to Available (installWorker).
}
