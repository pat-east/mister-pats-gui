#pragma once

// Sample MiSTer Main service for the host runner.
//   --set mainprogram.phase=idle|current|available|failed|done   puts the service into a phase
//   --set mainprogram.check=current|available|offline            what the next check finds
//   --set mainprogram.install=ok|fail                            how the next install ends
//   --set mainprogram.auto=0|1                                   the state machines advance by themselves (default on)

#include <algorithm>

#include "app/settings/MainProgramService.h"
#include "app/settings/SampleControl.h"

namespace patsgui {

class SampleMainProgramService : public MainProgramService, public SampleControl {
public:
    bool available() const override { return true; }
    MainProgramState state() const override { return state_; }
    bool startCheck() override {
        if (state_.phase == MainProgramState::Phase::Checking || state_.phase == MainProgramState::Phase::Installing) return false;
        const bool restart = state_.restartRequired;
        state_ = MainProgramState();
        state_.restartRequired = restart;
        state_.phase = MainProgramState::Phase::Checking;
        clock_ = 0.0f;
        return true;
    }
    bool startInstall() override {
        if (state_.phase != MainProgramState::Phase::Available) return false;
        state_.phase = MainProgramState::Phase::Installing;
        state_.fraction = 0.0f;
        clock_ = 0.0f;
        return true;
    }
    void cancel() override {
        if (state_.phase == MainProgramState::Phase::Checking) state_.phase = MainProgramState::Phase::Idle;
        else if (state_.phase == MainProgramState::Phase::Installing) state_.phase = MainProgramState::Phase::Available;
    }
    void update(float dt) override {
        if (!auto_) return;
        clock_ += dt;
        if (state_.phase == MainProgramState::Phase::Checking && clock_ >= 2.0f) {
            if (check_ == "offline") {
                state_.phase = MainProgramState::Phase::Failed;
                state_.message = "GitHub could not be reached";
                state_.detail = "curl exit 6";
            } else {
                state_.latestTag = "v0.9.2";
                state_.phase = check_ == "current" ? MainProgramState::Phase::Current : MainProgramState::Phase::Available;
            }
        } else if (state_.phase == MainProgramState::Phase::Installing) {
            state_.fraction = std::min(1.0f, clock_ / 3.0f);
            if (clock_ >= 3.0f) {
                if (install_ == "fail") {
                    state_.phase = MainProgramState::Phase::Failed;
                    state_.message = "The downloaded MiSTer Main did not pass the checks";
                    state_.detail = "the download does not match its checksum";
                } else {
                    state_.phase = MainProgramState::Phase::Done;
                    state_.installedNow = true;
                    state_.restartRequired = true;
                }
            }
        }
    }
    bool set(const std::string &key, const std::string &value) override {
        if (key == "mainprogram.phase") {
            const std::string &v = value;
            state_ = MainProgramState();
            state_.latestTag = "v0.9.2";
            if (v == "current") state_.phase = MainProgramState::Phase::Current;
            else if (v == "available") state_.phase = MainProgramState::Phase::Available;
            else if (v == "failed") { state_.phase = MainProgramState::Phase::Failed; state_.message = "GitHub could not be reached"; state_.detail = "curl exit 6"; }
            else if (v == "done") { state_.phase = MainProgramState::Phase::Done; state_.installedNow = true; state_.restartRequired = true; }
            else if (v != "idle") return false;
            return true;
        }
        if (key == "mainprogram.check") { check_ = value; return true; }
        if (key == "mainprogram.install") { install_ = value; return true; }
        if (key == "mainprogram.auto") { auto_ = sampleBool(value); return true; }
        return false;
    }
    std::vector<std::string> help() const override {
        return {"mainprogram.phase=idle|current|available|failed|done", "mainprogram.check=current|available|offline",
                "mainprogram.install=ok|fail", "mainprogram.auto=0|1"};
    }

private:
    MainProgramState state_;
    std::string check_ = "available", install_ = "ok";
    float clock_ = 0.0f;
    bool auto_ = true;
};

}  // namespace patsgui
