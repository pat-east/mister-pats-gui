#include "bridge/settings/AppMisterSettings.h"

#include <cctype>
#include <csignal>
#include <fstream>
#include <strings.h>
#include <sstream>

#include <sys/wait.h>
#include <unistd.h>

#include "CoreIndex.h"
#include "IniEdit.h"
#include "MisterIni.h"
#include "MraFile.h"
#include "SafeFileWrite.h"

namespace {

constexpr const char *kExampleIni = "/media/fat/MiSTer_example.ini";

std::string readAll(const std::string &path, bool &ok) {
    std::ifstream in(path, std::ios::binary);
    ok = bool(in);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

// The keys the installed Main knows: every "key=" and ";key=" line of its own example file.
std::set<std::string> keysOf(const std::string &text) {
    std::set<std::string> keys;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        size_t i = 0;
        while (i < line.size() && (line[i] == ';' || line[i] == '#' || line[i] == ' ' || line[i] == '\t')) ++i;
        const size_t start = i;
        while (i < line.size() && (std::islower((unsigned char)line[i]) || std::isdigit((unsigned char)line[i]) || line[i] == '_')) ++i;
        if (i > start && i < line.size() && line[i] == '=') keys.insert(line.substr(start, i - start));
    }
    return keys;
}

}  // namespace

AppMisterSettings::AppMisterSettings(const AdapterEnv &env) : env_(env), guard_(IniGuard::defaultPaths(), IniGuard::systemClock()) {}

bool AppMisterSettings::available() const { return true; }

bool AppMisterSettings::readSettings(std::map<std::string, std::string> &values, std::set<std::string> &known, std::string &error) {
    if (!MisterIni::readValues(values)) {
        error = "MiSTer.ini could not be read.";
        return false;
    }
    bool ok = false;
    const std::string example = readAll(kExampleIni, ok);
    known = ok ? keysOf(example) : std::set<std::string>();   // no example file: every setting is offered
    return true;
}

bool AppMisterSettings::readSection(const std::string &section, std::map<std::string, std::string> &values, std::string &error) {
    bool ok = false;
    const std::string text = readAll(MisterIni::kDefaultPath, ok);
    if (!ok) {
        error = "MiSTer.ini could not be read.";
        return false;
    }
    values = IniEdit::read(text, section);
    return true;
}

std::vector<patsgui::MisterService::CoreSection> AppMisterSettings::coreSections() {
    std::vector<CoreSection> out;
    for (const std::string &name : CoreIndex::coreNames(MraFile::mountedRoots())) {
        CoreSection c;
        c.name = name;
        out.push_back(c);
    }
    for (const char *name : {"arcade", "arcade_vertical"}) {   // MiSTer reads these for every arcade core (Main_MiSTer cfg.cpp)
        CoreSection c;
        c.name = name;
        c.arcade = true;
        out.push_back(c);
    }
    bool ok = false;
    const std::string text = readAll(MisterIni::kDefaultPath, ok);
    if (ok) {
        for (const std::string &name : IniEdit::sections(text)) {
            if (name == "MiSTer" || name.empty()) continue;
            bool found = false;
            for (CoreSection &c : out) {
                if (strcasecmp(c.name.c_str(), name.c_str()) == 0) { c.inFile = true; found = true; }
            }
            if (found) continue;
            CoreSection c;
            c.name = name;
            c.installed = false;
            c.inFile = true;
            out.push_back(c);
        }
    }
    return out;
}

bool AppMisterSettings::save(const std::vector<patsgui::SettingChange> &changes, std::string &error) {
    std::vector<IniEdit::Change> edits;
    for (const patsgui::SettingChange &c : changes) {
        IniEdit::Change e;
        e.section = c.section;
        e.key = c.key;
        e.unset = c.unset;
        e.value = c.value;
        edits.push_back(e);
    }
    std::string previous;
    if (!MisterIni::writeChanges(edits, error, &previous)) return false;
    bool ok = false;
    const std::string now = readAll(MisterIni::kDefaultPath, ok);
    if (!ok || now == previous) return true;   // nothing changed on disk: nothing to check after a restart
    {   // The change put the file back as the user last confirmed it: nothing is left to keep or undo, so no countdown after the restart.
        bool haveCopy = false;
        const std::string kept = readAll(IniGuard::defaultPaths().before, haveCopy);
        if (haveCopy && kept == now) { guard_.keep(); statusRead_ = false; return true; }
    }
    if (!guard_.arm(previous, error)) {
        // Without the copy there is no way back, so the write is not left standing.
        SafeFileWrite::atomicWrite(MisterIni::kDefaultPath, previous);
        return false;
    }
    statusRead_ = false;
    return true;
}

bool AppMisterSettings::restart(std::string &error) { return env_.context.settingsHost.rebootMister(error); }

std::vector<std::string> AppMisterSettings::changedKeys() const {
    std::vector<std::string> keys;
    bool okBefore = false, okNow = false;
    const std::string before = readAll(IniGuard::defaultPaths().before, okBefore);
    const std::string now = readAll(MisterIni::kDefaultPath, okNow);
    if (!okBefore || !okNow) return keys;
    // [MiSTer] keys by their name, a core's keys as "key (SNES)".
    std::vector<std::string> names = IniEdit::sections(before);
    for (const std::string &n : IniEdit::sections(now)) {
        bool have = false;
        for (const std::string &m : names) have = have || strcasecmp(m.c_str(), n.c_str()) == 0;
        if (!have) names.push_back(n);
    }
    for (const std::string &name : names) {
        const bool global = strcasecmp(name.c_str(), "MiSTer") == 0;
        const std::string tag = global ? "" : " (" + name + ")";
        const std::map<std::string, std::string> a = IniEdit::read(before, name), b = IniEdit::read(now, name);
        for (const auto &kv : b) {
            const auto it = a.find(kv.first);
            if (it == a.end() || it->second != kv.second) keys.push_back(kv.first + tag);
        }
        for (const auto &kv : a)
            if (!b.count(kv.first)) keys.push_back(kv.first + tag);
    }
    return keys;
}

// A detached shell that puts the old file back if this GUI cannot: it waits until 25 seconds after the GUI's own 30, and does nothing when
// the marker is gone by then. Double fork: no zombie, no signal handler change in this process.
void AppMisterSettings::startWatchdog() {
    if (watchdogStarted_) return;
    watchdogStarted_ = true;
    int limit = 0;
    const std::string script = guard_.watchdogScript(limit);
    if (script.empty()) return;
    const pid_t child = fork();
    if (child < 0) return;
    if (child == 0) {
        if (fork() != 0) _exit(0);
        setsid();
        for (int fd = 3; fd < 64; ++fd) close(fd);
        execl("/bin/sh", "sh", "-c", script.c_str(), (char *)nullptr);
        _exit(127);
    }
    int status = 0;
    waitpid(child, &status, 0);
}

patsgui::MisterService::Check AppMisterSettings::check() {
    if (!statusRead_) {
        statusRead_ = true;
        const IniGuard::Status s = guard_.status();   // the one read of the marker; the countdown below uses the clock only
        confirming_ = s.state == IniGuard::State::Confirming || s.state == IniGuard::State::Expired;
        startSeconds_ = s.state == IniGuard::State::Expired ? 0 : s.secondsLeft;
        startedAt_ = std::chrono::steady_clock::now();
        if (confirming_) changedKeys_ = changedKeys();
        if (confirming_ && s.state == IniGuard::State::Confirming) startWatchdog();
    }
    Check c;
    if (!confirming_) return c;
    const int elapsed = int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - startedAt_).count());
    c.confirming = true;
    c.secondsLeft = startSeconds_ - elapsed > 0 ? startSeconds_ - elapsed : 0;
    c.changedKeys = changedKeys_;
    return c;
}

void AppMisterSettings::keep() {
    guard_.keep();
    confirming_ = false;
}

bool AppMisterSettings::undo(std::string &error) {
    if (!guard_.revert(error)) return false;
    confirming_ = false;
    if (!env_.context.settingsHost.rebootMister(error)) return false;   // the old file is back even if the restart fails
    return true;
}

bool AppMisterSettings::takeUndoneNotice() { return guard_.takeRevertedNotice(); }
