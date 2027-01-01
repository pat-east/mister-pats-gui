// Host runner of the API service, for development: `build/api-service --api-service --config /tmp/x/api.txt --state-dir /tmp/x/state`.
// On the device the same code runs as `mister-gui --api-service`.
#include <memory>
#include <sys/stat.h>

#include <fstream>
#include <unistd.h>
#include "api/ApiCore.h"
#include "api/ApiMain.h"
#include "api/DirInstall.h"
#include "api/FileIni.h"
#include "api/IconSource.h"
#include "api/IniSource.h"
#include "api/InstallSource.h"
#include <cstdio>
#include "api/CurationStore.h"
#include "api/LibrarySource.h"
#include "api/KeyInput.h"
#include "api/MemoryPlaylists.h"
#include "api/MisterFacts.h"

namespace api {
namespace {

// A made-up library, so the library endpoints can be tried with curl on the development machine.
class SampleLibrary : public LibrarySource {
public:
    std::vector<LibSystem> systems() override {
        return {{"Genesis", "Consoles", false, 3, false, true}, {"NES", "Consoles", false, 2, false, true}, {"PSX", "Consoles", true, 1, false, false}};
    }
    bool gameInfoAvailable() override { return true; }
    std::vector<LibGame> gamesOf(const std::string &system, bool withFacts) override {
        std::vector<LibGame> games = games_(system);
        if (withFacts)
            for (LibGame &g : games) {
                if (g.title.find("Sonic") == 0) g.facts = {true, "Sega", "Sega", "Platform", "1991", "2", "4.5", "900"};
                else if (g.title.find("Streets") == 0) g.facts = {true, "Sega", "Sega", "Beat 'em up", "1991", "2", "4.6", "500"};
            }
        return games;
    }
    std::vector<LibGame> games_(const std::string &system) {
        if (system == "Genesis") return {{"/g/Genesis/Sonic The Hedgehog.md", "Sonic The Hedgehog", {}},
                                         {"/g/Genesis/Streets of Rage (Europe).md", "Streets of Rage", {{"/g/Genesis/Streets of Rage (Europe).md", "Europe"}, {"/g/Genesis/Streets of Rage (USA).md", "USA"}}}};
        if (system == "NES") return {{"/g/NES/Super Mario Bros.nes", "Super Mario Bros.", {}}};
        if (system == "PSX") return {{"/g/PSX/Metal Gear Solid", "Metal Gear Solid", {}}};
        return {};
    }
    std::string overview(const std::string &, const LibGame &game) override {
        return game.title.find("Sonic") == 0 ? "A made-up description for the development service." : std::string();
    }
    std::vector<std::string> favoritePaths() override { return {"/g/NES/Super Mario Bros.nes"}; }
    std::vector<std::string> recentPaths() override { return {"/g/Genesis/Sonic The Hedgehog.md"}; }
    long long fileSize(const std::string &) override { return 524288; }
};

}  // namespace

std::shared_ptr<LibrarySource> makeLibrarySource() { return std::make_shared<SampleLibrary>(); }
namespace {
class SampleFacts : public MisterFactsSource {
public:
    MisterFacts mister() override {
        MisterFacts f;
        f.hostname = "mister-sample";
        f.mainVersion = "261227";
        f.addresses = {"192.168.1.20"};
        f.uptimeSeconds = 3600;
        f.memoryTotal = 503ull << 20;
        f.memoryFree = 400ull << 20;
        f.storage = {{"SD card", 30ull << 30, 10ull << 30}};
        f.facts = {{"Machine", ""}, {"Processor", "ARMv7"}};
        return f;
    }
    GuiFeatures features() override { return GuiFeatures(); }
};
}  // namespace

// One lost game, so the curation calls can be tried too.
class SampleCuration : public CurationStore {
public:
    bool state(CurationState &out) override {
        CurationItem item;
        item.entryId = "0123456789abcdef";
        item.fileId = 1;
        item.system = "SNES";
        item.title = "Sample";
        item.path = "/media/fat/games/SNES/Sample.sfc";
        item.state = "proposal";
        item.userData = true;
        item.candidates = {{"/media/fat/games/SNES/RPG/Sample.sfc", "looks alike"}};
        out.fingerprints = out.files = 1;
        out.items = {item};
        return true;
    }
    bool targets(const std::string &entryId, const std::string &, long, std::vector<CurationTarget> &out) override {
        out = {{"/media/fat/games/SNES/RPG/Sample.sfc", "Sample", false}};
        return entryId == "0123456789abcdef";
    }
    ForgetResult forget(const std::string &entryId, long long fileId, bool, CurationForgotten &out) override {
        out.gameRemoved = true;
        return entryId == "0123456789abcdef" && fileId == 1 ? ForgetResult::Done : ForgetResult::NoSuchFile;
    }
    LocateResult locate(const std::string &entryId, long long fileId, const std::string &, bool) override {
        return entryId == "0123456789abcdef" && fileId == 1 ? LocateResult::Done : LocateResult::NoSuchFile;
    }
    // The development service has no database: it has no entries to read or change.
    CurationResult entry(const std::string &, CurationEntry &) override { return CurationResult::NoSuchEntry; }
    CurationResult rename(const std::string &, const std::string &, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEntry; }
    CurationResult reference(const std::string &, const std::string &, long, long, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEntry; }
    CurationResult prefer(const std::string &, long long, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEntry; }
    CurationResult merge(const std::string &, const std::string &, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEntry; }
    CurationResult split(const std::string &, const std::vector<long long> &, const std::string &, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEntry; }
    CurationResult edits(const std::string &, long, long, std::vector<CurationEdit> &, long &total) override { total = 0; return CurationResult::NoSuchEntry; }
    CurationResult undo(const std::string &, const CurationChange &, CurationOutcome &) override { return CurationResult::NoSuchEdit; }
    CurationResult suggestions(std::vector<CurationSuggestion> &) override { return CurationResult::Done; }
    CurationResult dismiss(const std::string &, bool) override { return CurationResult::NoSuchEntry; }
    CurationResult folders(std::vector<CurationFolders> &) override { return CurationResult::Done; }
    CurationResult setFolders(const std::string &, const std::vector<std::string> &, const std::vector<std::string> &, bool, CurationFolders &,
                              std::string &) override { return CurationResult::NoSuchEntry; }
};
std::shared_ptr<CurationStore> makeCurationStore() { return std::make_shared<SampleCuration>(); }

std::shared_ptr<MisterFactsSource> makeMisterFacts() { return std::make_shared<SampleFacts>(); }

namespace {
class SampleIcons : public IconSource {
public:
    std::vector<std::string> playlistIcons() override { return {"images", "controller", "star", "trophy"}; }
    std::vector<std::string> allIcons() override { return {"controller", "images", "star", "trophy", "x"}; }
    bool svg(const std::string &name, std::string &out) override {
        for (const std::string &n : allIcons()) if (n == name) { out = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\" fill=\"currentColor\" viewBox=\"0 0 16 16\"><path d=\"M2 2h12v12H2z\"/></svg>"; return true; }
        return false;
    }
};
}  // namespace

namespace {
// Presses nothing; says what it would press, so the key calls can be tried with curl on the development machine.
class SampleKeys : public KeyInput {
public:
    bool available() override { return true; }
    bool send(const std::vector<KeyStroke> &strokes, std::string &) override {
        for (const KeyStroke &s : strokes) {
            std::fprintf(stderr, "keys:");
            for (int c : s.codes) std::fprintf(stderr, " %d", c);
            std::fprintf(stderr, " (hold %d ms)\n", s.holdMs);
        }
        return true;
    }
};
}  // namespace

std::shared_ptr<KeyInput> makeKeyInput() { return std::make_shared<SampleKeys>(); }
std::function<std::string()> makeBackupLists() { return {}; }

std::shared_ptr<AchievementSource> makeAchievementSource() { return nullptr; }
std::shared_ptr<IconSource> makeIconSource() { return std::make_shared<SampleIcons>(); }

std::shared_ptr<InstallSource> makeInstallSource() {
    auto install = std::make_shared<DirInstall>();
    mkdir("build/run", 0755);
    for (const char *d : {"build/run/sd", "build/run/sd/games", "build/run/sd/games/NES", "build/run/sd/games/PSX", "build/run/usb0", "build/run/usb0/games", "build/run/usb0/games/NES"}) mkdir(d, 0755);
    install->addStorage("sd", "SD card", "sd", "build/run/sd");
    install->addStorage("usb0", "USB 0", "usb", "build/run/usb0");
    install->systems["NES"] = {"games/NES", {".nes", ".zip"}, false};
    install->systems["PSX"] = {"games/PSX", {".chd"}, true};
    return install;
}

// A scratch MiSTer.ini under build/run, so GET and PUT /mister/ini and /mister/settings can be tried with curl.
std::shared_ptr<IniSource> makeIniSource() {
    mkdir("build/run", 0755);
    FileIniPaths paths;
    paths.ini = "build/run/MiSTer.ini";
    paths.example = "build/run/MiSTer_example.ini";
    paths.backupDir = "build/run/mister-ini-backups";
    paths.guard = {paths.ini, "build/run/ini-pending", "build/run/ini-before.ini", "build/run/ini-reverted"};
    if (access(paths.ini.c_str(), R_OK) != 0) {
        std::ofstream("build/run/MiSTer.ini") << "[MiSTer]\nmain=mister-pat/MiSTer_gui\ngui=mister-pat/mister-gui\nvideo_mode=8\n";
        std::ofstream("build/run/MiSTer_example.ini") << "[MiSTer]\n;video_mode=8\n;vscale_mode=0\n";
    }
    return std::make_shared<FileIni>(paths, IniGuard::systemClock(), [] { return std::vector<std::string>{"SNES", "Genesis"}; });
}

std::shared_ptr<PlaylistStore> makePlaylistStore() {
    auto store = std::make_shared<MemoryPlaylists>();
    store->favorites.push_back({"NES", "/g/NES/Super Mario Bros.nes", "Super Mario Bros."});
    return store;
}

}  // namespace api

int main(int argc, char **argv) { return api::apiServiceMain(argc, argv); }
