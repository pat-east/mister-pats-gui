#pragma once

// Sample RetroAchievements service: the sign-in and the core check/install as settable state machines, so every page can
// be shown and driven on the host without a device or a network.
//
//   --set retroachievements.account=out|in        signed out / signed in as "SamplePlayer"
//   --set retroachievements.login=ok|rejected|offline|failed|slow   what the next sign-in ends with (slow: stays Working)
//   --set retroachievements.cores=none|some|all|outdated            what is installed now
//   --set retroachievements.check=ok|offline|nothing   what the next core check finds (nothing: all up to date)
//   --set retroachievements.install=ok|partial|fail    how the next install ends
//   --set retroachievements.profile=ready|nokey|loading|failed|empty   the Profile tab
//   --set retroachievements.game=ready|none|working|noset   the achievements of the game in the Game options
//   --set retroachievements.program=ready|missing|restart|unknown    what the MiSTer Main on the device can do
//   --set retroachievements.enabled=0|1
//   --set retroachievements.auto=0|1                   the state machines advance by themselves (default on)

#include <algorithm>
#include <map>

#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SampleControl.h"

namespace patsgui {

class SampleRetroAchievementsService : public RetroAchievementsService, public SampleControl {
public:
    SampleRetroAchievementsService() { setCores("some"); setProfile("ready"); setGame("ready"); }

    bool available() const override { return true; }

    bool enabled() const override { return enabled_; }
    void setEnabled(bool on) override { enabled_ = on; }

    bool hardcore() const override { return hardcore_; }
    bool setHardcore(bool on, std::string &) override { hardcore_ = on; return true; }

    RaAccount account() const override { return account_; }

    bool startLogin(const std::string &user, const std::string &password) override {
        (void)password;
        if (login_.state == RaLoginProgress::State::Working) return false;
        login_ = RaLoginProgress();
        login_.state = RaLoginProgress::State::Working;
        loginUser_ = user;
        loginClock_ = 0.0f;
        return true;
    }
    RaLoginProgress login() const override { return login_; }
    void cancelLogin() override { if (login_.state == RaLoginProgress::State::Working) login_ = RaLoginProgress(); }
    bool signOut(std::string &error) override {
        (void)error;
        account_ = RaAccount();
        return true;
    }

    RaCoreSummary coreSummary() const override {
        RaCoreSummary s;
        s.total = int(installedCores_.size());
        for (const RaCoreEntry &c : installedCores_) {
            if (c.status != RaCoreEntry::Status::Missing) ++s.installed;
            if (c.status == RaCoreEntry::Status::UpdateAvailable) ++s.outdated;
        }
        return s;
    }
    bool startCoreCheck() override {
        if (cores_.phase == RaCoreProgress::Phase::Checking || cores_.phase == RaCoreProgress::Phase::Installing) return false;
        cores_ = RaCoreProgress();
        cores_.cores = installedCores_;
        cores_.phase = RaCoreProgress::Phase::Checking;
        coreClock_ = 0.0f;
        return true;
    }
    bool startCoreInstall() override {
        if (cores_.phase != RaCoreProgress::Phase::Ready || cores_.pending == 0) return false;
        cores_.phase = RaCoreProgress::Phase::Installing;
        cores_.fraction = 0.0f;
        cores_.done = cores_.failed = 0;
        coreClock_ = 0.0f;
        return true;
    }
    void cancelCores() override {
        if (cores_.phase == RaCoreProgress::Phase::Checking) cores_ = RaCoreProgress();
        else if (cores_.phase == RaCoreProgress::Phase::Installing) cores_.phase = RaCoreProgress::Phase::Done;
    }
    RaCoreProgress cores() const override { return cores_; }

    bool hasApiKey() const override { return profile_.state != RaProfile::State::NeedsKey; }
    bool saveApiKey(const std::string &key) override {
        if (key.empty()) { profile_ = RaProfile(); return true; }
        if (profile_.state == RaProfile::State::NeedsKey) setProfile("ready");
        return true;
    }
    RaProfile profile() const override { return profile_; }
    void refreshProfile(bool) override {}

    // A flat picture per path, so the host runner shows where the badges go (the colour comes from the path).
    ui::ImagePtr image(const std::string &path) override {
        auto it = images_.find(path);
        if (it != images_.end()) return it->second;
        uint32_t h = 2166136261u;
        for (char c : path) h = (h ^ uint8_t(c)) * 16777619u;
        auto img = std::make_shared<ui::Image>(64, 64);
        const bool locked = path.find("_lock") != std::string::npos;
        const uint32_t base = locked ? 0xFF4A4F5Cu : (0xFF000000u | (((h >> 3) & 0x7F) + 0x50) << 16 | (((h >> 11) & 0x7F) + 0x50) << 8 | (((h >> 19) & 0x7F) + 0x50));
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) img->row(y)[x] = (x < 4 || y < 4 || x >= 60 || y >= 60) ? 0xFF1E2230u : base;
        img->setOpaque(true);
        images_[path] = img;
        return img;
    }
    std::map<std::string, ui::ImagePtr> images_;

    RaGameProgress gameProgress(const std::string &, const std::string &) override { return game_; }
    RaGameProgress gameProgressById(long long gameId) override {
        RaGameProgress g = game_;
        for (const RaRecentGame &r : profile_.games)
            if (r.gameId == gameId) g.title = r.title;
        return g;
    }

    RaProgram program() const override { return program_; }
    void refreshProgram() override {}

    void update(float dt) override {
        if (!autoAdvance_) return;
        if (login_.state == RaLoginProgress::State::Working && loginResult_ != "slow") {
            loginClock_ += dt;
            if (loginClock_ >= 1.5f) finishLogin();
        }
        coreClock_ += dt;
        if (cores_.phase == RaCoreProgress::Phase::Checking) {
            const int n = int(cores_.cores.size());
            cores_.fraction = std::min(1.0f, coreClock_ / 3.0f);
            cores_.current = cores_.cores.empty() ? std::string() : cores_.cores[std::min(n - 1, int(cores_.fraction * n))].name;
            if (coreClock_ >= 3.0f) finishCheck();
        } else if (cores_.phase == RaCoreProgress::Phase::Installing) {
            cores_.fraction = std::min(1.0f, coreClock_ / 5.0f);
            if (coreClock_ >= 5.0f) finishInstall();
        }
    }

    bool set(const std::string &key, const std::string &value) override {
        if (key == "retroachievements.account") {
            account_ = RaAccount();
            if (value == "in") { account_.signedIn = true; account_.user = "SamplePlayer"; account_.score = 12345; account_.softcoreScore = 678; }
            return value == "in" || value == "out";
        }
        if (key == "retroachievements.login") { loginResult_ = value; return true; }
        if (key == "retroachievements.cores") { return setCores(value); }
        if (key == "retroachievements.check") { checkResult_ = value; return true; }
        if (key == "retroachievements.install") { installResult_ = value; return true; }
        if (key == "retroachievements.game") return setGame(value);
        if (key == "retroachievements.profile") return setProfile(value);
        if (key == "retroachievements.program") {
            if (value == "ready") program_.state = RaProgram::State::Ready;
            else if (value == "missing") program_.state = RaProgram::State::Missing;
            else if (value == "restart") program_.state = RaProgram::State::RestartNeeded;
            else if (value == "unknown") program_.state = RaProgram::State::Unknown;
            else return false;
            return true;
        }
        if (key == "retroachievements.enabled") { enabled_ = sampleBool(value); return true; }
        if (key == "retroachievements.auto") { autoAdvance_ = sampleBool(value); return true; }
        return false;
    }
    std::vector<std::string> help() const override {
        return {"retroachievements.account=out|in", "retroachievements.login=ok|rejected|offline|failed|slow",
                "retroachievements.cores=none|some|all|outdated", "retroachievements.check=ok|offline|nothing",
                "retroachievements.install=ok|partial|fail", "retroachievements.profile=ready|nokey|loading|failed|empty", "retroachievements.game=ready|none|working|noset", "retroachievements.program=ready|missing|restart|unknown", "retroachievements.enabled=0|1", "retroachievements.auto=0|1"};
    }

private:
    bool setProfile(const std::string &v) {
        profile_ = RaProfile();
        if (v == "nokey") return true;
        if (v != "ready" && v != "loading" && v != "failed" && v != "empty") return false;
        profile_.state = v == "loading" ? RaProfile::State::Loading : v == "failed" ? RaProfile::State::Failed : RaProfile::State::Ready;
        if (v == "empty") { profile_.points = 0; profile_.softcore = 0; profile_.fetchedAt = "29 Nov 22:41"; return true; }
        profile_.points = 12345;
        profile_.softcore = 678;
        profile_.fetchedAt = "29 Nov 22:41";
        profile_.games = {{"Street Fighter II Turbo: Hyper Fighting", "SNES/Super Famicom", "Images/000648.png", "29 Nov 2026", 1, 32, 648},
                          {"Super Mario World", "SNES/Super Famicom", "Images/00228.png", "28 Nov 2026", 12, 89, 228},
                          {"Sonic the Hedgehog", "Mega Drive/Genesis", "Images/00229.png", "21 Nov 2026", 4, 50, 229},
                          {"Pokemon Red Version", "Game Boy", "Images/00230.png", "14 Nov 2026", 0, 75, 230},
                          {"Final Fantasy VII", "PlayStation", "Images/00231.png", "2 Nov 2026", 3, 69, 231}};
        profile_.achievements = {
            {"Protagonist's Pride", "Win a round with Ryu on any difficulty", "Street Fighter II Turbo: Hyper Fighting", "1001", 2, "29 Nov 2026", false},
            {"To the Stars!", "Reach the Star Road", "Super Mario World", "1002", 5, "28 Nov 2026", false},
            {"Yoshi's Island 1", "Complete Yoshi's Island 1 and find the secret exit", "Super Mario World", "1003", 3, "28 Nov 2026", false},
            {"Donut Plains 1", "Complete Donut Plains 1", "Super Mario World", "1004", 2, "28 Nov 2026", false},
            {"Green Hill Zone", "Finish Act 1 without losing a ring", "Sonic the Hedgehog", "1005", 5, "21 Nov 2026", false},
            {"First Steps", "Leave Pallet Town", "Pokemon Red Version", "1006", 1, "14 Nov 2026", false}};
        if (v == "failed") { profile_.message = "RetroAchievements could not be reached."; profile_.detail = "curl exit 6"; }
        return true;
    }
    bool setGame(const std::string &v) {
        game_ = RaGameProgress();
        if (v == "none") return true;
        if (v == "working") { game_.phase = RaGameProgress::Phase::Working; return true; }
        if (v == "noset") { game_.phase = RaGameProgress::Phase::NoSet; return true; }
        if (v != "ready") return false;
        game_.phase = RaGameProgress::Phase::Ready;
        game_.title = "Street Fighter II Turbo: Hyper Fighting";
        game_.achieved = {{"Protagonist's Pride", "Win a round with Ryu on any difficulty", "2001", 2, "29 Nov 2026", false}};
        game_.notAchieved = {{"National Pride", "Win a match as the fighter of your country", "2002", 2, "", false},
                             {"Knock Out", "Win a round by a knock out", "2003", 3, "", false},
                             {"Masked Fighter", "Win a match as Balrog", "2004", 3, "", false},
                             {"Tiger Victory", "Win a match as Sagat without losing a round", "2005", 5, "", false},
                             {"Karate Baka Ichidai", "Beat the game as Ken on the default difficulty", "2006", 10, "", false},
                             {"Washizaki", "Beat the game as M. Bison on level 8 difficulty", "2007", 25, "", false}};
        game_.earned = int(game_.achieved.size());
        game_.total = int(game_.achieved.size() + game_.notAchieved.size());
        game_.pointsEarned = 2;
        game_.pointsTotal = 2 + 2 + 3 + 3 + 5 + 10 + 25;
        return true;
    }
    RaGameProgress game_{[] { RaGameProgress g; return g; }()};

    RaProfile profile_;

    bool setCores(const std::string &v) {
        static const char *const names[] = {"NES", "SNES", "MegaDrive", "GBA", "Gameboy", "SMS", "N64", "PSX",
                                            "MegaCD", "NeoGeo", "TurboGrafx16", "S32X", "Atari7800", "Saturn", "VirtualBoy"};
        installedCores_.clear();
        const int total = int(sizeof(names) / sizeof(names[0]));
        for (int i = 0; i < total; ++i) {
            RaCoreEntry e;
            e.name = names[i];
            e.bytes = 4000000 + uint64_t(i) * 100000;
            const bool has = v == "all" || v == "outdated" || (v == "some" && i < 8);
            e.status = has ? RaCoreEntry::Status::UpToDate : RaCoreEntry::Status::Missing;
            if (has) e.installedVersion = "v1.0";
            if (v == "outdated" && i % 3 == 0) e.status = RaCoreEntry::Status::UpdateAvailable;
            installedCores_.push_back(e);
        }
        return v == "none" || v == "some" || v == "all" || v == "outdated";
    }

    void finishLogin() {
        const std::string &r = loginResult_;
        if (r == "ok") {
            login_.state = RaLoginProgress::State::Done;
            login_.user = loginUser_.empty() ? "SamplePlayer" : loginUser_;
            login_.score = 12345;
            login_.softcoreScore = 678;
            account_.signedIn = true;
            account_.user = login_.user;
            account_.score = login_.score;
            account_.softcoreScore = login_.softcoreScore;
        } else if (r == "rejected") {
            login_.state = RaLoginProgress::State::Rejected;
        } else if (r == "offline") {
            login_.state = RaLoginProgress::State::Unavailable;
            login_.detail = "curl: (6) Could not resolve host: retroachievements.org";
        } else {
            login_.state = RaLoginProgress::State::Failed;
            login_.detail = "The configuration file could not be written";
        }
    }
    void finishCheck() {
        if (checkResult_ == "offline") {
            cores_.phase = RaCoreProgress::Phase::Failed;
            cores_.message = "RetroAchievements could not be reached";
            cores_.detail = "GitHub: HTTP 0";
            return;
        }
        cores_.cores = installedCores_;
        cores_.pending = 0;
        cores_.pendingBytes = 0;
        for (RaCoreEntry &c : cores_.cores) {
            c.latestVersion = "v1.1";
            if (checkResult_ == "nothing") { if (c.status == RaCoreEntry::Status::Missing) c.status = RaCoreEntry::Status::UpToDate; }
            if (c.status == RaCoreEntry::Status::Missing || c.status == RaCoreEntry::Status::UpdateAvailable) {
                ++cores_.pending;
                cores_.pendingBytes += c.bytes;
            }
        }
        cores_.fraction = 1.0f;
        cores_.phase = RaCoreProgress::Phase::Ready;
    }
    void finishInstall() {
        for (RaCoreEntry &c : installedCores_)
            if (c.status == RaCoreEntry::Status::Missing || c.status == RaCoreEntry::Status::UpdateAvailable) {
                c.status = RaCoreEntry::Status::UpToDate;
                c.installedVersion = "v1.1";
            }
        cores_.done = cores_.pending;
        cores_.failed = 0;
        if (installResult_ == "partial" && cores_.pending > 1) {
            cores_.done = cores_.pending - 1;
            cores_.failed = 1;
            cores_.detail = "Gameboy: the download did not match its checksum";
        } else if (installResult_ == "fail") {
            cores_.done = 0;
            cores_.failed = cores_.pending;
            cores_.detail = "Not enough free space on the SD card";
        }
        cores_.phase = RaCoreProgress::Phase::Done;
        cores_.fraction = 1.0f;
    }

    bool enabled_ = false;
    bool hardcore_ = false;
    RaProgram program_{RaProgram::State::Ready};
    RaAccount account_;
    RaLoginProgress login_;
    std::string loginUser_, loginResult_ = "ok", checkResult_ = "ok", installResult_ = "ok";
    float loginClock_ = 0.0f, coreClock_ = 0.0f;
    bool autoAdvance_ = true;
    std::vector<RaCoreEntry> installedCores_;
    RaCoreProgress cores_;
};

}  // namespace patsgui
