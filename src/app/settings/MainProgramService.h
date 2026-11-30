#pragma once

// What the System category's "MiSTer Main" row needs from the host (0.9.1, no Classic counterpart). The MiSTer Main is the program the
// stock MiSTer hands over to (`main=mister-pat/MiSTer_gui`): it starts this GUI and runs the games. Every GUI release ships the newest
// one; the GUI updater installs it with the library, and this service is the explicit check and install (also for an installation whose
// updater predates this). The host side is src/legacy/bridge/settings/AppMainProgramSettings; the checks are src/legacy/MainBinary.*.
// Plan: _vnext/RETROACHIEVEMENTS.md, "Rollout".
//
// The comparison is by hash against the newest release, so a development build always reads "Update available". That is by design.

#include <string>

namespace patsgui {

struct MainProgramState {
    enum class Phase {
        Idle,         // not checked in this session
        Checking,     // asks GitHub for the newest release (3 small files) and hashes the installed program
        Current,      // the installed program is the one of the newest release
        Available,    // it differs: the newest release's program can be installed
        Installing,   // downloads, verifies and replaces it
        Done,         // installed; see restartRequired
        Failed        // the check or the install failed (message / detail)
    };
    Phase phase = Phase::Idle;
    std::string latestTag;          // "v0.9.2" once a check succeeded
    bool restartRequired = false;   // a new program was installed in this session: it starts with the next restart
    bool installedNow = false;      // Done: replaced (false: it was already current)
    float fraction = 0.0f;          // Installing: 0..1 (an estimate: the size is not known beforehand)
    std::string message;            // Failed: what went wrong in plain words
    std::string detail;             // Failed: the technical reason, one small line
};

class MainProgramService {
public:
    virtual ~MainProgramService() = default;
    virtual bool available() const = 0;
    virtual MainProgramState state() const = 0;
    virtual bool startCheck() = 0;       // false: a check or an install is running
    virtual bool startInstall() = 0;     // only in phase Available; false otherwise
    virtual void cancel() = 0;           // stops a check or an install; the installed program stays whole
    virtual void update(float deltaSeconds) = 0;
};

}  // namespace patsgui
