#pragma once

// Sample MiSTer service: an in-memory MiSTer.ini for the host runner and the tests.
//   mister.check=none|confirming   the 30-second check is running (30 seconds, counted by update())
//   mister.fail=none|save|restart  the next save / restart fails
//   mister.known=all|old           old: the Main does not know the CEC keys, so they are hidden

#include <cstdlib>

#include "app/settings/MisterService.h"
#include "app/settings/SampleControl.h"

namespace patsgui {

class SampleMisterService : public MisterService, public SampleControl {
public:
    std::map<std::string, std::string> file = {{"vga_mode", "rgb"}, {"composite_sync", "1"}, {"vsync_adjust", "2"}, {"hdr", "1"}, {"video_mode", "8"}};
    std::map<std::string, std::map<std::string, std::string>> sections = {{"SNES", {{"video_mode", "6"}}}};   // core sections in the file
    std::vector<std::string> installedCores = {"Genesis", "NES", "PSX", "SNES"};
    std::vector<std::string> arcadeCores = {"arcade", "arcade_vertical"};
    std::set<std::string> knownKeys;
    bool confirming = false;
    int seconds = 30;
    std::string fail = "none";
    int saves = 0, restarts = 0, kept = 0, undone = 0;
    bool undoneNotice = false;
    std::vector<SettingChange> lastSaved;

    bool available() const override { return true; }
    bool readSettings(std::map<std::string, std::string> &values, std::set<std::string> &known, std::string &error) override {
        (void)error;
        values = file;
        known = knownKeys;
        return true;
    }
    bool readSection(const std::string &section, std::map<std::string, std::string> &values, std::string &) override {
        const auto it = sections.find(section);
        values = it == sections.end() ? std::map<std::string, std::string>() : it->second;
        return true;
    }
    std::vector<CoreSection> coreSections() override {
        std::vector<CoreSection> out;
        for (const std::string &n : installedCores) { CoreSection c; c.name = n; c.inFile = sections.count(n) != 0; out.push_back(c); }
        for (const std::string &n : arcadeCores) { CoreSection c; c.name = n; c.arcade = true; c.inFile = sections.count(n) != 0; out.push_back(c); }
        for (const auto &kv : sections) {
            bool have = false;
            for (const CoreSection &c : out) have = have || c.name == kv.first;
            if (!have) { CoreSection c; c.name = kv.first; c.installed = false; c.inFile = true; out.push_back(c); }
        }
        return out;
    }
    bool save(const std::vector<SettingChange> &changes, std::string &error) override {
        if (fail == "save") { error = "no space left on device"; return false; }
        for (const SettingChange &c : changes) {
            std::map<std::string, std::string> &target = c.section.empty() ? file : sections[c.section];
            if (c.unset) target.erase(c.key);
            else target[c.key] = c.value;
        }
        lastSaved = changes;
        ++saves;
        return true;
    }
    bool restart(std::string &error) override {
        if (fail == "restart") { error = "Operation not permitted"; return false; }
        ++restarts;
        return true;
    }
    Check check() override {
        Check c;
        c.confirming = confirming;
        c.secondsLeft = seconds;
        c.changedKeys = {"video_mode", "vscale_mode", "vsync_adjust"};
        return c;
    }
    void keep() override { confirming = false; ++kept; }
    bool undo(std::string &) override { confirming = false; undoneNotice = true; ++undone; return true; }
    bool takeUndoneNotice() override { const bool n = undoneNotice; undoneNotice = false; return n; }

    bool set(const std::string &key, const std::string &v) override {
        if (key == "mister.check") { confirming = v == "confirming"; seconds = 30; return true; }
        if (key == "mister.seconds") { seconds = std::atoi(v.c_str()); return true; }
        if (key == "mister.fail") { fail = v; return true; }
        if (key == "mister.known") { knownKeys = v == "old" ? std::set<std::string>{"video_mode", "vscale_mode", "vsync_adjust", "hdr", "vga_mode", "composite_sync", "hdmi_audio_96k", "ntsc_mode", "vga_scaler"} : std::set<std::string>(); return true; }
        return false;
    }
    std::vector<std::string> help() const override { return {"mister.check=none|confirming", "mister.seconds=0..30", "mister.fail=none|save|restart", "mister.known=all|old"}; }
};

}  // namespace patsgui
