#pragma once

// Sample Extra games service for the host runner and tests: two games (Killer Instinct and Killer Instinct 2, as in the catalog), states in
// memory, an install that advances over a few seconds. The words of the Status are the device's (src/device/ExtraCoreChecks.cpp).
//   extragames.state=mixed|ready|empty|none   the starting states (mixed: the first needs its disk image, the second is not installed)

#include <algorithm>

#include "app/settings/ExtraGamesService.h"
#include "app/settings/SampleControl.h"

namespace patsgui {

class SampleExtraGamesService : public ExtraGamesService, public SampleControl {
public:
    std::vector<std::string> calls;   // "install:<id>", "remove:<id>", "play:<id>", "refresh", "cancel"

    SampleExtraGamesService() { load("mixed"); }

    bool available() const override { return true; }

    void update(float dt) override {
        if (work_.state != ExtraGamesWork::State::Working) return;
        elapsed_ += dt;
        if (work_.task == ExtraGamesWork::Task::Install) {
            work_.fileCount = 2;
            work_.totalBytes = 4205588;
            const float f = std::min(1.0f, elapsed_ / 3.0f);
            work_.bytes = uint64_t(double(work_.totalBytes) * f);
            work_.fileIndex = f < 0.8f ? 0 : 1;
            work_.phase = f < 0.8f ? ExtraGamesWork::Phase::Downloading : f < 0.9f ? ExtraGamesWork::Phase::Verifying : ExtraGamesWork::Phase::Installing;
        }
        if (elapsed_ >= 3.0f) finish();
    }

    std::vector<ExtraGame> games() const override { return games_; }
    bool checking() const override { return false; }
    void refresh() override { calls.push_back("refresh"); }

    bool startInstall(const std::string &id, bool) override {
        if (work_.busy() || !find(id)) return false;
        calls.push_back("install:" + id);
        work_ = ExtraGamesWork();
        work_.task = ExtraGamesWork::Task::Install;
        work_.state = ExtraGamesWork::State::Working;
        work_.gameId = id;
        elapsed_ = 0.0f;
        return true;
    }
    bool startRemove(const std::string &id) override {
        if (work_.busy() || !find(id)) return false;
        calls.push_back("remove:" + id);
        work_ = ExtraGamesWork();
        work_.task = ExtraGamesWork::Task::Remove;
        work_.state = ExtraGamesWork::State::Working;
        work_.gameId = id;
        elapsed_ = 2.5f;   // removing is quick
        return true;
    }
    void cancel() override {
        calls.push_back("cancel");
        if (work_.busy() && work_.phase != ExtraGamesWork::Phase::Installing) work_.state = ExtraGamesWork::State::Cancelled;
    }
    ExtraGamesWork work() const override { return work_; }
    bool play(const std::string &id, std::string &error) override {
        calls.push_back("play:" + id);
        const ExtraGame *g = find(id);
        if (!g || !g->ready) { error = "not ready"; return false; }
        return true;
    }

    bool set(const std::string &key, const std::string &v) override {
        if (key != "extragames.state") return false;
        load(v);
        return true;
    }
    std::vector<std::string> help() const override { return {"extragames.state=mixed|ready|empty"}; }

private:
    static ExtraGame make(const char *id, const char *title, const char *year, const char *zip, const char *dir) {
        ExtraGame g;
        g.id = id;
        g.title = title;
        g.year = year;
        g.maker = "Rare / Nintendo (Midway license)";
        g.summary = std::string("Midway's arcade fighter ") + year + ", as a MiSTer core.";
        g.diskNeeded = true;
        g.romTarget = std::string("games/mame/") + zip + ".zip";
        g.diskTarget = std::string("games/") + dir + "/" + dir + ".img";
        g.diskHint = std::string("The hard disk image must be a raw .img, not a CHD. Convert it on your computer first: chdman extracthd -i ") + dir + ".chd -o " + dir + ".img";
        g.coreVersion = "20261119";
        g.license = "GPL-3.0";
        g.source = "https://github.com/MiSTer-devel/Arcade-KillerInstinct_MiSTer";
        g.requirement = "Needs an SDRAM module of any size.";
        g.tested = "2026-12-01";
        g.notes = {"Original 320 x 240 video; the core offers original and wide screen aspect ratios."};
        g.files = {{"Arcade-KillerInstinct_20261119.rbf", "_Extra/cores", 4203720, true, false}, {std::string(title) + ".mra", "_Extra", 1868, false, false}};
        return g;
    }

    void load(const std::string &state) {
        games_.clear();
        work_ = ExtraGamesWork();
        if (state == "empty") return;
        ExtraGame a = make("killer-instinct", "Killer Instinct", "1994", "kinst", "kinst");
        ExtraGame b = make("killer-instinct-2", "Killer Instinct 2", "1996", "kinst2", "kinst2");
        if (state == "ready") {
            for (ExtraGame *g : {&a, &b}) { g->install = ExtraGame::Install::Installed; g->installedVersion = g->coreVersion; g->romFound = g->crcOk = g->diskFound = g->ready = true; g->status = "Ready"; for (auto &f : g->files) f.present = true; }
            b.install = ExtraGame::Install::UpdateAvailable;
            b.installedVersion = "20261030";
            a.coreSharedWith = "Killer Instinct 2";
            b.coreSharedWith = "Killer Instinct";
        } else {   // mixed: the first is installed and needs its disk image, the second is not installed (its core is there)
            a.install = ExtraGame::Install::Installed;
            a.installedVersion = a.coreVersion;
            a.romFound = a.crcOk = true;
            a.chdFound = true;
            a.status = "Needs " + a.diskTarget + ", not the CHD";
            for (auto &f : a.files) f.present = true;
            a.coreSharedWith = "Killer Instinct 2";
            b.files[0].present = true;
            b.status = "Not installed";
            b.coreSharedWith = "Killer Instinct";
        }
        games_ = {a, b};
    }

    ExtraGame *find(const std::string &id) {
        for (ExtraGame &g : games_)
            if (g.id == id) return &g;
        return nullptr;
    }
    const ExtraGame *find(const std::string &id) const { return const_cast<SampleExtraGamesService *>(this)->find(id); }

    void finish() {
        ExtraGame *g = find(work_.gameId);
        if (g) {
            if (work_.task == ExtraGamesWork::Task::Install) {
                g->install = ExtraGame::Install::Installed;
                g->installedVersion = g->coreVersion;
                g->status = "Needs " + g->romTarget;
                g->romFound = g->crcOk = g->diskFound = g->ready = false;
                for (auto &f : g->files) f.present = true;
            } else {
                g->install = ExtraGame::Install::NotInstalled;
                g->ready = false;
                g->status = "Not installed";
                for (auto &f : g->files) f.present = f.core;   // the shared core stays
                work_.shared = {"_Extra/cores/Arcade-KillerInstinct_20261119.rbf"};
            }
        }
        work_.state = ExtraGamesWork::State::Done;
    }

    std::vector<ExtraGame> games_;
    ExtraGamesWork work_;
    float elapsed_ = 0.0f;
};

}  // namespace patsgui
