#pragma once

// Sample Migration service for the host runner and tests: done after a few polls, or failed.

#include "app/settings/MigrationService.h"
#include "app/settings/SampleControl.h"

namespace patsgui {

class SampleMigrationService : public MigrationService, public SampleControl {
public:
    bool fail = false;
    int polls = 3;   // updates until the job ends
    int starts = 0;

    bool available() const override { return true; }
    MigrationPlan plan() const override { return {43, 14713, 204, 40, 8}; }
    void start() override { ++starts; left_ = polls; }
    State update() override {
        if (!starts) return State::Idle;
        if (left_ > 0) { --left_; return State::Running; }
        return fail ? State::Failed : State::Done;
    }

    float progress() const override { return starts && polls > 0 ? float(polls - left_) / float(polls) : 0.0f; }

    bool set(const std::string &key, const std::string &v) override {
        if (key == "migration.fail") { fail = sampleBool(v); return true; }
        return false;
    }
    std::vector<std::string> help() const override { return {"migration.fail=0|1"}; }

private:
    int left_ = 0;
};

}  // namespace patsgui
