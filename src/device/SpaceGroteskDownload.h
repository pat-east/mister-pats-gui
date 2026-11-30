#pragma once

#include <string>
#include <vector>

#include "Downloader.h"

class SpaceGroteskDownload {
public:
    enum class State { Idle, Running, Done, Failed };

    bool start();
    void step();
    State state() const { return state_; }
    bool running() const { return state_ == State::Running; }
    std::string status() const;
    const std::string &error() const { return error_; }

    // The two font files of the interface text (Space Grotesk, downloaded on request) and whether both are installed
    // and valid TrueType files. Without them the built-in font is used.
    static const char *boldPath();
    static const char *regularPath();
    static bool available();   // reads both files: call it when something is shown once, not every frame
    // The same answer, remembered: the look is read every frame. invalidateAvailability() after the files changed.
    static bool availableCached();
    static void invalidateAvailability();

private:
    Downloader downloader_;
    std::vector<std::string> missing_;
    size_t next_ = 0;
    bool showStartedFrame_ = false;
    State state_ = State::Idle;
    std::string error_;
};
