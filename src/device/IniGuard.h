#pragma once

#include <functional>
#include <string>

#include "Paths.h"

// The keep-or-undo step for changes to MiSTer.ini (Settings -> MiSTer). After a save the old file is kept next to a small marker;
// after the restart the GUI gives the user 30 seconds to keep the new settings. No answer (or a power cycle, a crash, a black screen
// nobody can read) puts the old file back. The pieces:
//
//   arm()      after a successful write: keep a copy of the old MiSTer.ini and write the marker (with this boot's id).
//   status()   at every GUI start: None / SavedNotRestarted (no restart yet, no countdown) / Confirming (seconds left) / Expired.
//   keep()     the user kept them: marker and copy go.
//   revert()   restore the old file (atomic, checked), remove marker and copy, leave a note for the next start.
//   watchdogScript()  a shell script the GUI starts detached while Confirming: it restores the old file and reboots if the marker is
//              still there a few seconds after the GUI's own 30 seconds (the GUI crashed or hangs).
//
// Writes: three small files per change (copy, marker, one marker update); nothing is polled on the SD card.
class IniGuard {
public:
    struct Paths {
        std::string ini, marker, before, revertedNote;
    };
    struct Clock {
        std::function<std::string()> bootId;   // /proc/sys/kernel/random/boot_id
        std::function<double()> uptime;        // seconds since boot (/proc/uptime)
    };
    enum class State { None, SavedNotRestarted, Confirming, Expired };
    struct Status {
        State state = State::None;
        int secondsLeft = 0;   // Confirming
    };

    static constexpr int kKeepSeconds = 30;      // what the user gets to look at the new settings
    static constexpr int kWatchdogSlack = 25;    // the watchdog waits this much longer than the GUI itself

    static Paths defaultPaths();
    static Clock systemClock();

    IniGuard(const Paths &paths, const Clock &clock) : paths_(paths), clock_(clock) {}

    // `previousContent` is MiSTer.ini as it was before the write. If a marker from an earlier save in the same boot exists
    // (saved, not restarted yet), the older copy stays: undo goes back to what the user last confirmed.
    bool arm(const std::string &previousContent, std::string &error);
    Status status();
    // The same answer without changing anything: a look from another process (the API) must not start the 30 seconds before the GUI shows them.
    // While the countdown has not begun it says Confirming with the full time.
    Status peek();
    bool keep();
    bool revert(std::string &error);
    // True once after a revert (and clears the note): the GUI then tells the user their changes were undone.
    bool takeRevertedNotice();
    // The script for the watchdog; empty unless Confirming. `limit` is an uptime in seconds.
    std::string watchdogScript(int &limitUptime);

private:
    struct Marker {
        std::string bootId, armedBoot;
        double armedUptime = -1;
        bool valid = false;
    };
    Marker readMarker() const;
    bool writeMarker(const Marker &m) const;

    Paths paths_;
    Clock clock_;
};
