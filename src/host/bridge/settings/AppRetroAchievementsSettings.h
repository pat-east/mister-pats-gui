#pragma once

// Host side of the RetroAchievements service: implements src/app/settings/RetroAchievementsService.h. New in 0.9.1; there is no
// Classic code to port, so this adapter owns its small pieces: the files (RaFiles), the HTTPS requests (RaHttp, curl) and two worker
// threads (the sign-in; the core check and install). Design: _vnext/RETROACHIEVEMENTS.md.
//   Needs: Context::preferences (retroAchievementsEnabled), VerifiedDownloader, UpdateFiles::sha256, MiniJson.
//
// The sign-in asks RetroAchievements once (r=login2). The core list comes from the GitHub releases of odelot's core repositories
// (api.github.com, one request per core, newest release); every download is checked against the sha256 that GitHub reports for the
// release asset before it replaces anything, and the previous core stays until the new one is verified. Nothing retries by itself.

#include <atomic>
#include <deque>
#include <memory>
#include <set>
#include <map>
#include <unordered_map>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

#include "app/settings/RetroAchievementsService.h"
#include "bridge/settings/AdapterEnv.h"
#include "bridge/settings/RaFiles.h"

class Image;   // the Classic bitmap (src/device/Image.h)

class AppRetroAchievementsSettings : public patsgui::RetroAchievementsService {
public:
    explicit AppRetroAchievementsSettings(const AdapterEnv &env, const RaFiles::Paths &paths = RaFiles::Paths());
    ~AppRetroAchievementsSettings() override;

    bool available() const override { return true; }
    bool enabled() const override;
    void setEnabled(bool on) override;
    bool hardcore() const override;
    bool setHardcore(bool on, std::string &error) override;
    patsgui::RaAccount account() const override;
    bool startLogin(const std::string &user, const std::string &password) override;
    patsgui::RaLoginProgress login() const override;
    void cancelLogin() override;
    bool signOut(std::string &error) override;
    patsgui::RaCoreSummary coreSummary() const override;
    bool startCoreCheck() override;
    bool startCoreInstall() override;
    void cancelCores() override;
    patsgui::RaCoreProgress cores() const override;
    bool hasApiKey() const override;
    bool saveApiKey(const std::string &key) override;
    patsgui::RaProfile profile() const override;
    void refreshProfile(bool force) override;
    patsgui::RaGameProgress gameProgress(const std::string &romPath, const std::string &core) override;
    patsgui::RaGameProgress gameProgressById(long long gameId) override;
    void refreshGameById(long long gameId) override;
    patsgui::RaGameProgress peekGameById(long long gameId) override;
    void refreshGame(const std::string &romPath) override;
    void preloadGameSets(const std::vector<long long> &gameIds) override;
    ui::ImagePtr image(const std::string &path) override;
    patsgui::RaProgram program() const override;
    void refreshProgram() override;
    void update(float deltaSeconds) override;

    // The systems RetroAchievements has cores for, in the order the pages list them (odelot/<name>_MiSTer, asset <name>.rbf).
    static const std::vector<std::string> &coreNames();

private:
    struct Latest {
        bool ok = false;
        std::string tag, sha256, url;
        uint64_t bytes = 0;
        std::string problem;   // not ok: why
    };

    void loginWorker(std::string user, std::string password);
    void checkWorker();
    void installWorker();
    void programWorker();
    void profileWorker(std::string user, std::string key);
    void gameWorker(std::string user, std::string key);
    // The shared part of gameProgress / gameProgressById: finds or queues the entry `key` and starts the worker. The caller holds the lock.
    patsgui::RaGameProgress askGame(const std::string &key, int console, long long gameId);
    void forceRefresh(const std::string &entry);   // a known entry is asked at the network again; the caller holds the lock
    void imageWorker();
    // The hash -> game id table of one console (from memory, the card or the network; the list is kept for a week).
    bool gameIdFor(int console, const std::string &hash, const std::string &key, long long &gameId, std::string &message, std::string &detail);
    void buildReady();                           // fills cores_ from installed_ and latest_ (caller holds the lock)
    const RaFiles::InstalledCore *installedCore(const std::string &name) const;
    void joinFinished();
    void syncKeyFromFile();   // picks up a key written to the file by hand or by tools/ra-set-key.sh (caller does not hold the lock)
    std::string coreFor(const std::string &core) const;   // the Launcher's core resolver

    AdapterEnv env_;
    RaFiles::Paths paths_;
    mutable std::mutex mutex_;
    patsgui::RaAccount account_;
    patsgui::RaLoginProgress login_;
    std::vector<RaFiles::InstalledCore> installed_;
    patsgui::RaCoreProgress cores_;
    std::vector<Latest> latest_;                 // parallel to coreNames(); empty until a check ran
    time_t checkedAt_ = 0;

    struct GameEntry {
        patsgui::RaGameProgress progress;
        long long fetchedAt = 0;
        int console = 0;
        long long gameId = 0;
        bool queued = false;
        bool cacheOnly = false;     // a warm-up from the card (preloadGameSets): no network; the entry is dropped when there is no saved set
        bool forceFetch = false;    // asked for by the user (Refresh): the network is asked even when the saved set is fresh
        long long retryAfter = 0;   // Failed: not asked again before this time
    };
    std::map<std::string, GameEntry> games_;                                              // by ROM path
    std::map<int, std::unordered_map<std::string, long long>> gameLists_;                 // console -> hash -> game id
    std::vector<std::string> gameQueue_;
    // Pictures: the worker puts decoded files in `decoded_`; image() turns one into a ui::Image on the calling thread (the framework's image ids are not thread safe).
    std::map<std::string, ui::ImagePtr> images_;
    std::map<std::string, std::shared_ptr<::Image>> decoded_;
    struct ImageFail { long long retryAt = 0; int attempts = 0; bool permanent = false; };
    std::set<std::string> imageQueued_;
    std::map<std::string, ImageFail> imageFailed_;   // a picture that did not arrive: asked again later (the network may not be up yet), never for good unless RA has none
    std::deque<std::string> imageQueue_;
    std::map<std::string, long long> imageWantedAt_;   // path -> the last time a screen asked for it (ms, steady clock): what is on screen is fetched first
    bool hardcore_ = false;
    patsgui::RaProfile profile_;
    std::string apiKey_;
    long long profileFetchedAt_ = 0;
    patsgui::RaProgram program_;
    bool programAsked_ = false;

    std::thread loginThread_, coreThread_, programThread_, profileThread_, gameThread_, imageThread_;
    std::atomic<bool> loginCancel_{false}, coreCancel_{false};
    std::atomic<bool> loginRunning_{false}, coreRunning_{false}, programRunning_{false}, profileRunning_{false}, gameRunning_{false}, imageRunning_{false};
};
