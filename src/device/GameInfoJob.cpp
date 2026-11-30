#include "GameInfoJob.h"

#include <sys/stat.h>

#include "DebugLog.h"
#include "LibretroIndex.h"

namespace {
const char *kScratch = MISTER_PAT_ROOT "/game-info.part";
}

void GameInfoJob::start(const GameDatabase &database, const std::vector<std::string> &systemKeys,
                        const std::string &directory) {
    directory_ = directory;
    systems_.clear();
    position_ = 0;
    jobOpen_ = false;
    updated_ = without_ = 0;
    error_.clear();
    for (const DatabaseSystem &system : database.systems()) {
        if (system.count == 0) continue;
        if (!systemKeys.empty()) {
            bool wanted = false;
            for (const std::string &key : systemKeys) wanted = wanted || key == system.key;
            if (!wanted) continue;
        }
        const std::string platform = LibretroIndex::platformFor(system.key);
        if (platform.empty()) { ++without_; continue; }
        systems_.push_back({system.key, system.name, platform});
    }
    if (systems_.empty()) {
        error_ = "None of your systems has game information online.";
        state_ = State::Failed;
        return;
    }
    mkdir(directory_.c_str(), 0755);
    state_ = State::Working;
    DebugLog::info("game info: starting, " + std::to_string(systems_.size()) + " systems");
}

void GameInfoJob::step() {
    if (state_ != State::Working) return;
    if (position_ >= systems_.size()) {
        state_ = updated_ == 0 ? State::Failed : State::Done;
        if (state_ == State::Failed) error_ = "Could not download game information. Check the Internet connection.";
        DebugLog::info("game info: done, " + std::to_string(updated_) + " systems written");
        return;
    }
    const Entry &entry = systems_[position_];
    if (!jobOpen_) {
        job_ = LibretroMetadata::begin(entry.key, entry.platform, directory_);
        jobOpen_ = true;
    }
    if (LibretroMetadata::step(job_, downloader_, kScratch)) return;   // more fields of this system follow
    if (LibretroMetadata::wrote(job_)) {
        ++updated_;
    } else {   // libretro has no files for it (disc systems), or the download failed
        ++without_;
        DebugLog::warn("game info: " + entry.name + ": " + job_.error);
    }
    jobOpen_ = false;
    ++position_;
}

void GameInfoJob::cancel() {
    if (state_ != State::Working) return;
    error_ = "Stopped. The game information already saved was kept.";
    state_ = State::Failed;
}

float GameInfoJob::progress() const {
    if (state_ == State::Done) return 1.0f;
    if (systems_.empty()) return 0.0f;
    const size_t fields = LibretroMetadata::fields().size();
    const size_t inJob = jobOpen_ ? job_.next : 0;
    return float(position_ * fields + inJob) / float(systems_.size() * fields);
}

std::string GameInfoJob::statusLine() const {
    switch (state_) {
        case State::Working:
            return position_ < systems_.size() ? "Loading game information for " + systems_[position_].name + "\xE2\x80\xA6"
                                               : "Finishing\xE2\x80\xA6";
        case State::Done:
            return "Game information for " + std::to_string(updated_) + (updated_ == 1 ? " system" : " systems");
        case State::Failed: return error_;
        default: return std::string();
    }
}
