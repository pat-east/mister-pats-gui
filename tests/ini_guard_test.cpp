// Host-side checks for IniGuard, the keep-or-undo step: the old file comes back unless the user keeps the change in time.
//
// Build and run:  make -f tests/Makefile run   (or: make ../build/tests/ini_guard_test)

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "../src/device/IniGuard.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-70s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

const std::string kDir = "/tmp/ini_guard_test";
void writeFile(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; }
std::string readFile(const std::string &path) { std::ifstream in(path, std::ios::binary); std::ostringstream b; b << in.rdbuf(); return b.str(); }
bool exists(const std::string &path) { return bool(std::ifstream(path)); }

struct Rig {
    std::string boot = "boot-A";
    double up = 100;
    IniGuard::Paths paths;
    IniGuard make() {
        IniGuard::Clock clock;
        clock.bootId = [this] { return boot; };
        clock.uptime = [this] { return up; };
        return IniGuard(paths, clock);
    }
};

}  // namespace

int main() {
    std::system(("rm -rf '" + kDir + "' && mkdir -p '" + kDir + "'").c_str());
    Rig rig;
    rig.paths = {kDir + "/MiSTer.ini", kDir + "/ini-pending", kDir + "/ini-before.ini", kDir + "/ini-reverted"};
    const std::string oldIni = "[MiSTer]\nhdr=0\n", newIni = "[MiSTer]\nhdr=1\n";
    std::string error;

    writeFile(rig.paths.ini, oldIni);
    IniGuard g = rig.make();
    check(g.status().state == IniGuard::State::None, "nothing pending: None");

    // save: write the new file, arm with the old content
    writeFile(rig.paths.ini, newIni);
    check(g.arm(oldIni, error), "arm succeeds");
    check(readFile(rig.paths.before) == oldIni && exists(rig.paths.marker), "arm: copy of the old file and the marker exist");
    check(g.status().state == IniGuard::State::SavedNotRestarted, "same boot: saved, not restarted (no countdown)");
    check(g.watchdogScript(*std::make_unique<int>()).empty(), "same boot: no watchdog");

    // a second save in the same boot keeps the older copy
    writeFile(rig.paths.ini, "[MiSTer]\nhdr=2\n");
    check(g.arm(newIni, error) && readFile(rig.paths.before) == oldIni, "second save before the restart keeps the first copy");

    // restart: new boot, first look starts the countdown
    rig.boot = "boot-B"; rig.up = 40;
    IniGuard g2 = rig.make();
    {   // a look that starts nothing (the API's): the full time, and the marker is untouched so the GUI still starts the 30 seconds
        const std::string markerBefore = readFile(rig.paths.marker);
        rig.up = 55;
        IniGuard::Status p = g2.peek();
        check(p.state == IniGuard::State::Confirming && p.secondsLeft == 30 && readFile(rig.paths.marker) == markerBefore, "peek after the restart: 30 seconds, nothing written");
        check(g2.peek().secondsLeft == 30, "peek again later: still the full time (the countdown has not begun)");
        rig.up = 40;
    }
    IniGuard::Status s = g2.status();
    check(s.state == IniGuard::State::Confirming && s.secondsLeft == 30, "after the restart: Confirming with 30 seconds");
    rig.up = 45;
    check(g2.peek().secondsLeft == 25, "peek while it runs: the seconds left, nothing changes");
    rig.up = 40;
    rig.up = 50;
    s = g2.status();
    check(s.state == IniGuard::State::Confirming && s.secondsLeft == 20, "ten seconds later: 20 left");
    int limit = 0;
    std::string script = g2.watchdogScript(limit);
    check(limit == 40 + 30 + IniGuard::kWatchdogSlack && script.find("limit=95") != std::string::npos, "watchdog limit is 25 seconds after the GUI's own 30");
    check(script.find(rig.paths.marker) != std::string::npos && script.find("reboot") != std::string::npos, "watchdog script names the marker and reboots");

    // a GUI restart (back from a game) must not extend the countdown
    IniGuard g3 = rig.make();
    rig.up = 60;
    check(g3.status().secondsLeft == 10, "a new GUI process keeps counting from the first look");

    // nothing pressed: expired, revert
    rig.up = 71;
    check(g3.status().state == IniGuard::State::Expired, "after 30 seconds: Expired");
    check(g3.revert(error), "revert succeeds");
    check(readFile(rig.paths.ini) == oldIni, "revert: the old MiSTer.ini is back");
    check(!exists(rig.paths.marker) && !exists(rig.paths.before), "revert: marker and copy are gone");
    check(g3.status().state == IniGuard::State::None, "after the revert: None");
    check(g3.takeRevertedNotice() && !g3.takeRevertedNotice(), "the 'undone' note is given once");

    // kept in time
    writeFile(rig.paths.ini, newIni);
    rig.boot = "boot-B"; rig.up = 500;
    IniGuard g4 = rig.make();
    check(g4.arm(oldIni, error), "second round: arm");
    rig.boot = "boot-C"; rig.up = 30;
    IniGuard g5 = rig.make();
    check(g5.status().state == IniGuard::State::Confirming, "second round: Confirming");
    rig.up = 45;
    check(g5.keep() && g5.status().state == IniGuard::State::None && readFile(rig.paths.ini) == newIni && !exists(rig.paths.before),
          "kept: marker and copy go, the new file stays");

    // power cycle while confirming: the old file comes back
    writeFile(rig.paths.ini, newIni);
    rig.boot = "boot-C"; rig.up = 100;
    IniGuard g6 = rig.make();
    g6.arm(oldIni, error);
    rig.boot = "boot-D"; rig.up = 20;
    IniGuard g7 = rig.make();
    g7.status();   // Confirming, armed in boot-D
    rig.boot = "boot-E"; rig.up = 15;
    IniGuard g8 = rig.make();
    check(g8.status().state == IniGuard::State::Expired, "power cycle during the countdown: Expired (undo)");

    // no copy: no check that cannot undo anything
    writeFile(rig.paths.marker, "bootid=boot-X\n");
    std::remove(rig.paths.before.c_str());
    check(rig.make().status().state == IniGuard::State::None && !exists(rig.paths.marker), "marker without a copy is dropped, no stuck check");

    std::printf("\n%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
