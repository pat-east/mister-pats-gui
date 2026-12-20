#include "IniGuard.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "SafeFileWrite.h"

namespace {

bool readFile(const std::string &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

bool exists(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return bool(in);
}

std::string trimLine(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

}  // namespace

IniGuard::Paths IniGuard::defaultPaths() {
    Paths p;
    p.ini = "/media/fat/MiSTer.ini";
    p.marker = MISTER_PAT_ROOT "/ini-pending";
    p.before = MISTER_PAT_ROOT "/ini-before.ini";
    p.revertedNote = MISTER_PAT_ROOT "/ini-reverted";
    return p;
}

IniGuard::Clock IniGuard::systemClock() {
    Clock c;
    c.bootId = [] {
        std::string id;
        if (readFile("/proc/sys/kernel/random/boot_id", id)) return trimLine(id.substr(0, id.find('\n')));
        return std::string();
    };
    c.uptime = [] {
        std::ifstream in("/proc/uptime");
        double up = 0;
        in >> up;
        return up;
    };
    return c;
}

IniGuard::Marker IniGuard::readMarker() const {
    Marker m;
    std::string text;
    if (!readFile(paths_.marker, text)) return m;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trimLine(line);
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "bootid") m.bootId = value;
        else if (key == "armedboot") m.armedBoot = value;
        else if (key == "armed") m.armedUptime = std::atof(value.c_str());
    }
    m.valid = !m.bootId.empty();
    return m;
}

bool IniGuard::writeMarker(const Marker &m) const {
    std::string text = "bootid=" + m.bootId + "\n";
    if (m.armedUptime >= 0) {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.1f", m.armedUptime);
        text += "armedboot=" + m.armedBoot + "\narmed=" + buffer + "\n";
    }
    return SafeFileWrite::atomicWrite(paths_.marker, text);
}

bool IniGuard::arm(const std::string &previousContent, std::string &error) {
    const Marker existing = readMarker();
    const std::string boot = clock_.bootId();
    if (boot.empty()) { error = "The start-up id of the MiSTer could not be read."; return false; }
    // An older copy from the same boot stays: it is what the user last confirmed.
    const bool keepOlder = existing.valid && existing.bootId == boot && exists(paths_.before);
    if (!keepOlder && !SafeFileWrite::atomicWrite(paths_.before, previousContent)) {
        error = "A copy of the old settings could not be kept.";
        return false;
    }
    Marker m;
    m.bootId = boot;
    if (!writeMarker(m)) {
        error = "The note for the 30-second check could not be written.";
        return false;
    }
    return true;
}

IniGuard::Status IniGuard::status() {
    Status s;
    Marker m = readMarker();
    if (!m.valid) return s;
    if (!exists(paths_.before)) {
        // Nothing to go back to: do not hold the user in a check that cannot undo anything.
        std::remove(paths_.marker.c_str());
        return s;
    }
    const std::string boot = clock_.bootId();
    if (m.bootId == boot) { s.state = State::SavedNotRestarted; return s; }

    const double now = clock_.uptime();
    if (m.armedUptime < 0) {
        m.armedBoot = boot;
        m.armedUptime = now;
        writeMarker(m);   // if this fails the countdown simply starts again at the next look: never earlier than now
        s.state = State::Confirming;
        s.secondsLeft = kKeepSeconds;
        return s;
    }
    if (m.armedBoot != boot || now < m.armedUptime) { s.state = State::Expired; return s; }   // a power cycle while confirming
    const double left = kKeepSeconds - (now - m.armedUptime);
    if (left <= 0) { s.state = State::Expired; return s; }
    s.state = State::Confirming;
    s.secondsLeft = int(left + 0.999);
    return s;
}

IniGuard::Status IniGuard::peek() {
    Status s;
    const Marker m = readMarker();
    if (!m.valid || !exists(paths_.before)) return s;
    const std::string boot = clock_.bootId();
    if (m.bootId == boot) { s.state = State::SavedNotRestarted; return s; }
    if (m.armedUptime < 0) { s.state = State::Confirming; s.secondsLeft = kKeepSeconds; return s; }
    const double now = clock_.uptime();
    if (m.armedBoot != boot || now < m.armedUptime) { s.state = State::Expired; return s; }
    const double left = kKeepSeconds - (now - m.armedUptime);
    if (left <= 0) { s.state = State::Expired; return s; }
    s.state = State::Confirming;
    s.secondsLeft = int(left + 0.999);
    return s;
}

bool IniGuard::keep() {
    std::remove(paths_.marker.c_str());
    std::remove(paths_.before.c_str());
    return true;
}

bool IniGuard::revert(std::string &error) {
    std::string old;
    if (!readFile(paths_.before, old) || old.empty()) {
        error = "The copy of the old settings is missing.";
        return false;
    }
    if (!SafeFileWrite::atomicWrite(paths_.ini, old)) {
        error = "The old MiSTer.ini could not be put back.";
        return false;
    }
    std::string check;
    if (!readFile(paths_.ini, check) || check != old) {
        error = "The old MiSTer.ini did not check out after it was put back.";
        return false;
    }
    std::remove(paths_.marker.c_str());
    std::remove(paths_.before.c_str());
    SafeFileWrite::atomicWrite(paths_.revertedNote, "reverted\n");
    return true;
}

bool IniGuard::takeRevertedNotice() {
    if (!exists(paths_.revertedNote)) return false;
    std::remove(paths_.revertedNote.c_str());
    return true;
}

std::string IniGuard::watchdogScript(int &limitUptime) {
    limitUptime = 0;
    const Marker m = readMarker();
    if (!m.valid || m.armedUptime < 0 || m.armedBoot != clock_.bootId()) return std::string();
    limitUptime = int(m.armedUptime) + kKeepSeconds + kWatchdogSlack;
    // Plain sh (busy box): while the marker exists and the uptime is below the limit, wait. Past the limit: the same revert the GUI does
    // (copy through a temp file, rename), remove marker and copy, leave the note, sync, reboot.
    std::ostringstream s;
    s << "limit=" << limitUptime << "\n"
      << "while [ -f '" << paths_.marker << "' ]; do\n"
      << "  up=$(cut -d. -f1 /proc/uptime)\n"
      << "  if [ \"$up\" -ge \"$limit\" ]; then\n"
      << "    if [ -s '" << paths_.before << "' ] && cp '" << paths_.before << "' '" << paths_.ini << ".revert' && mv '" << paths_.ini
      << ".revert' '" << paths_.ini << "'; then\n"
      << "      rm -f '" << paths_.marker << "' '" << paths_.before << "'\n"
      << "      echo reverted > '" << paths_.revertedNote << "'\n"
      << "      sync\n"
      << "      reboot\n"
      << "    fi\n"
      << "    exit 0\n"
      << "  fi\n"
      << "  sleep 3\n"
      << "done\n";
    return s.str();
}
