#include "bridge/settings/AppRetroAchievementsSettings.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "Image.h"
#include "Launcher.h"
#include "MiniJson.h"
#include "Preferences.h"
#include "SafeFileWrite.h"
#include "UpdateFiles.h"
#include "VerifiedDownloader.h"
#include "bridge/settings/RaGameHash.h"
#include "bridge/settings/RaHttp.h"
#include "bridge/settings/RaProfile.h"

using patsgui::RaAccount;
using patsgui::RaCoreEntry;
using patsgui::RaCoreProgress;
using patsgui::RaCoreSummary;
using patsgui::RaLoginProgress;

namespace {

constexpr const char *kLoginUrl = "https://retroachievements.org/dorequest.php";
constexpr const char *kApiBase = "https://api.github.com/repos/odelot/";
constexpr const char *kDownloadPrefix = "https://github.com/odelot/";
constexpr time_t kCheckValidSeconds = 600;                           // a check is reused for ten minutes (GitHub allows 60 requests an hour)
constexpr uint64_t kFreeSpaceMargin = 100ull * 1024 * 1024;           // always leave this much on the card
constexpr uint64_t kMaxCoreBytes = 64ull * 1024 * 1024;               // a core is about 4 MB; anything beyond this is not one

bool makeDirectories(const std::string &path) {
    for (size_t i = 1; i <= path.size(); ++i) {
        if (i != path.size() && path[i] != '/') continue;
        const std::string part = path.substr(0, i);
        if (mkdir(part.c_str(), 0755) != 0 && errno != EEXIST) return false;
    }
    return true;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string wipe(std::string &s) {
    std::fill(s.begin(), s.end(), '\0');
    s.clear();
    return std::string();
}

}  // namespace

const std::vector<std::string> &AppRetroAchievementsSettings::coreNames() {
    static const std::vector<std::string> names = {"NES", "SNES", "MegaDrive", "GBA", "Gameboy", "SMS", "N64", "PSX",
                                                   "MegaCD", "NeoGeo", "TurboGrafx16", "S32X", "Atari7800", "Saturn", "VirtualBoy"};
    return names;
}

AppRetroAchievementsSettings::AppRetroAchievementsSettings(const AdapterEnv &env, const RaFiles::Paths &paths)
    : env_(env), paths_(paths) {
    // Two small files and a stat per core, once: the rest of the session works from memory.
    RaFiles::Credentials credentials;
    RaFiles::AccountRecord record;
    const bool haveConfig = RaFiles::loadCredentials(paths_, credentials);
    const bool haveRecord = RaFiles::loadAccount(paths_, record);
    account_.user = haveConfig ? credentials.user : std::string();
    if (haveConfig && haveRecord && !credentials.user.empty() && !credentials.password.empty() &&
        strcasecmp(credentials.user.c_str(), record.user.c_str()) == 0) {
        account_.signedIn = true;
        account_.score = record.score;
        account_.softcoreScore = record.softcoreScore;
    }
    wipe(credentials.password);
    hardcore_ = RaFiles::loadOption(paths_, "hardcore", "0") == "1";

    // The Web API key and the last profile answer (two small files, once).
    apiKey_ = RaFiles::loadApiKey(paths_);
    if (!apiKey_.empty()) {
        profile_.state = patsgui::RaProfile::State::Idle;
        std::string json, why;
        long long fetched = 0;
        if (RaFiles::loadProfileCache(paths_, fetched, json) && RaProfile::parseSummary(json, profile_, why)) {
            profileFetchedAt_ = fetched;
            profile_.fetchedAt = RaProfile::niceTime(fetched);
            profile_.state = patsgui::RaProfile::State::Ready;
        }
    }

    // From here on a game starts with the RetroAchievements core of its system when RetroAchievements is on and that core is installed.
    env_.context.launcher.setCoreResolver([this](const std::string &core) { return coreFor(core); });
    env_.context.library.setAutomaticCoreHook([this](const std::string &core) { return coreFor(core); });   // System to core association shows the core that starts

    for (const RaFiles::InstalledCore &core : RaFiles::loadManifest(paths_)) {
        const std::vector<std::string> &names = coreNames();
        if (std::find(names.begin(), names.end(), core.name) == names.end()) continue;
        struct stat info{};
        if (stat((paths_.coresDirectory + "/" + core.name + ".rbf").c_str(), &info) == 0 && S_ISREG(info.st_mode)) installed_.push_back(core);
    }
}

std::string AppRetroAchievementsSettings::coreFor(const std::string &core) const {
    if (!enabled()) return core;
    const std::string name = RaFiles::raCoreFor(core);
    if (name.empty()) return core;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!installedCore(name)) return core;   // not installed: the normal core, nothing to choose
    const std::string prefix = "/media/fat/";
    std::string dir = paths_.coresDirectory;
    if (dir.compare(0, prefix.size(), prefix) == 0) dir = dir.substr(prefix.size());   // an MGL names the core relative to /media/fat
    return dir + "/" + name;
}

AppRetroAchievementsSettings::~AppRetroAchievementsSettings() {
    env_.context.launcher.setCoreResolver(nullptr);   // the launcher outlives this adapter
    env_.context.library.setAutomaticCoreHook(nullptr);
    loginCancel_ = true;
    coreCancel_ = true;
    if (loginThread_.joinable()) loginThread_.join();
    if (coreThread_.joinable()) coreThread_.join();
    if (programThread_.joinable()) programThread_.join();
    if (profileThread_.joinable()) profileThread_.join();
    if (gameThread_.joinable()) gameThread_.join();
    if (imageThread_.joinable()) imageThread_.join();
}

bool AppRetroAchievementsSettings::enabled() const { return env_.context.preferences.retroAchievementsEnabled(); }
void AppRetroAchievementsSettings::setEnabled(bool on) { env_.context.preferences.setRetroAchievementsEnabled(on); }

bool AppRetroAchievementsSettings::hardcore() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return hardcore_;
}

bool AppRetroAchievementsSettings::setHardcore(bool on, std::string &error) {
    if (!RaFiles::saveOption(paths_, "hardcore", on ? "1" : "0", error)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    hardcore_ = on;
    return true;
}

RaAccount AppRetroAchievementsSettings::account() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return account_;
}

void AppRetroAchievementsSettings::joinFinished() {
    if (!loginRunning_ && loginThread_.joinable()) loginThread_.join();
    if (!coreRunning_ && coreThread_.joinable()) coreThread_.join();
    if (!programRunning_ && programThread_.joinable()) programThread_.join();
    if (!profileRunning_ && profileThread_.joinable()) profileThread_.join();
    if (!gameRunning_ && gameThread_.joinable()) gameThread_.join();
    if (!imageRunning_ && imageThread_.joinable()) imageThread_.join();
}

void AppRetroAchievementsSettings::update(float) {
    joinFinished();
    if (!programAsked_) refreshProgram();   // once, when the Settings tab first runs
}

// ---- The profile -------------------------------------------------------------------------------------------------

// The key file is read when the user asks for the profile (tab shown, A) and when a game is looked at the first time, not every frame: it is a few
// bytes, and it lets a key put there with tools/ra-set-key.sh (or corrected by hand) take effect without restarting the GUI.
void AppRetroAchievementsSettings::syncKeyFromFile() {
    const std::string onDisk = RaFiles::loadApiKey(paths_);
    std::lock_guard<std::mutex> lock(mutex_);
    if (onDisk == apiKey_) return;
    apiKey_ = onDisk;
    profileFetchedAt_ = 0;
    games_.clear();                 // answers asked with the old key are asked again
    profile_ = patsgui::RaProfile();
    if (!onDisk.empty()) profile_.state = patsgui::RaProfile::State::Idle;
}

bool AppRetroAchievementsSettings::hasApiKey() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !apiKey_.empty();
}

bool AppRetroAchievementsSettings::saveApiKey(const std::string &key) {
    std::string error;
    if (!RaFiles::saveApiKey(paths_, key, error)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    apiKey_ = key;
    profileFetchedAt_ = 0;
    profile_ = patsgui::RaProfile();
    if (!key.empty()) profile_.state = patsgui::RaProfile::State::Idle;
    return true;
}

patsgui::RaProfile AppRetroAchievementsSettings::profile() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return profile_;
}

void AppRetroAchievementsSettings::refreshProfile(bool force) {
    joinFinished();
    if (!profileRunning_) syncKeyFromFile();
    if (profileRunning_) return;
    std::string user, key;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (apiKey_.empty()) { profile_.state = patsgui::RaProfile::State::NeedsKey; return; }
        // The saved answer is kept for ten minutes: opening the tab again and again asks the network once (and the card never).
        if (!force && profileFetchedAt_ > 0 && time(nullptr) - profileFetchedAt_ < 600 && profile_.state == patsgui::RaProfile::State::Ready) return;
        user = account_.user;
        key = apiKey_;
        profile_.state = patsgui::RaProfile::State::Loading;
        profile_.message.clear();
        profile_.detail.clear();
    }
    profileRunning_ = true;
    profileThread_ = std::thread([this, user, key]() { profileWorker(user, key); });
}

namespace {
// A badge never changes, but a profile picture does (same path, new image): the saved copy is asked for again after a day.
bool userPicStale(const std::string &path, const std::string &file) {
    if (path.compare(0, 8, "UserPic/") != 0) return false;
    struct stat info{};
    if (stat(file.c_str(), &info) != 0) return false;
    return time(nullptr) - info.st_mtime > 24 * 3600;
}
}  // namespace

void AppRetroAchievementsSettings::profileWorker(std::string user, std::string key) {
    struct Wipe { std::string &s; ~Wipe() { std::fill(s.begin(), s.end(), '\0'); s.clear(); } } wipe{key};
    auto fail = [&](const std::string &message, const std::string &detail) {
        std::lock_guard<std::mutex> lock(mutex_);
        profile_.state = patsgui::RaProfile::State::Failed;   // the last good answer stays in games / achievements
        profile_.message = message;
        profile_.detail = detail;
        profileRunning_ = false;
        if (env_.invalidate) env_.invalidate();
    };
    if (user.empty()) { fail("Sign in to RetroAchievements first.", std::string()); return; }
    const std::string url = "https://retroachievements.org/API/API_GetUserSummary.php?y=" + key + "&u=" + user + "&g=15&a=12";
    std::atomic<bool> never{false};
    const RaHttpResult http = RaHttp::request(url, {}, {}, 512 * 1024, 30, never);
    if (http.status == 0) { fail("RetroAchievements could not be reached.", http.error); return; }
    if (http.status == 401 || http.status == 403) { fail("RetroAchievements did not accept the Web API key.", "HTTP " + std::to_string(http.status)); return; }
    patsgui::RaProfile fresh;
    std::string why;
    if (http.status != 200 || !RaProfile::parseSummary(http.body, fresh, why)) {
        fail(why.empty() ? "RetroAchievements gave an answer that could not be used." : why, "HTTP " + std::to_string(http.status));
        return;
    }
    const long long now = time(nullptr);
    std::string cacheError;
    RaFiles::saveProfileCache(paths_, now, http.body, cacheError);   // one small write per refresh; a failure only means no saved copy
    std::lock_guard<std::mutex> lock(mutex_);
    fresh.state = patsgui::RaProfile::State::Ready;
    fresh.fetchedAt = RaProfile::niceTime(now);
    profile_ = fresh;
    profileFetchedAt_ = now;
    profileRunning_ = false;
    if (!fresh.userPic.empty()) {   // a changed avatar: drop the picture in memory when the saved file is old, so image() asks again
        std::string name = fresh.userPic;
        std::replace(name.begin(), name.end(), '/', '_');
        if (userPicStale(fresh.userPic, paths_.directory + "/images/" + name)) images_.erase(fresh.userPic);
    }
    if (env_.invalidate) env_.invalidate();
}

// ---- Pictures ----------------------------------------------------------------------------------------------------------

namespace {
long long steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Only "Badge/..." and "Images/..." of RetroAchievements, plain characters: this ends up in a URL and a file name.
bool imagePathOk(const std::string &path) {
    if (path.size() > 80 || (path.compare(0, 6, "Badge/") != 0 && path.compare(0, 7, "Images/") != 0 && path.compare(0, 8, "UserPic/") != 0)) return false;
    if (path.size() < 5 || path.compare(path.size() - 4, 4, ".png") != 0) return false;
    for (char c : path)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '/' || c == '_' || c == '.')) return false;
    return path.find("..") == std::string::npos && path.find("//") == std::string::npos;
}
}  // namespace

ui::ImagePtr AppRetroAchievementsSettings::image(const std::string &path) {
    if (!imagePathOk(path)) return ui::ImagePtr();
    joinFinished();
    std::lock_guard<std::mutex> lock(mutex_);
    auto have = images_.find(path);
    if (have != images_.end()) return have->second;
    auto ready = decoded_.find(path);
    if (ready != decoded_.end()) {   // on this thread: ui::Image takes its id from a counter that is not thread safe
        const std::shared_ptr<::Image> &src = ready->second;
        auto img = std::make_shared<ui::Image>(src->width(), src->height());
        for (int y = 0; y < src->height(); ++y) std::copy(src->row(y), src->row(y) + src->width(), img->row(y));
        img->setOpaque(src->opaque());
        images_[path] = img;
        decoded_.erase(ready);
        return img;
    }
    if (imageQueued_.count(path)) { imageWantedAt_[path] = steadyMs(); return ui::ImagePtr(); }   // still on screen: it stays at the front
    auto failed = imageFailed_.find(path);
    if (failed != imageFailed_.end()) {
        // The network may not have been up yet (it comes up half a minute after the GUI): ask again after 30 s, at most five times, while the
        // picture is wanted; a picture RetroAchievements does not have (404) is not asked for again.
        if (failed->second.permanent || failed->second.attempts >= 5 || time(nullptr) < failed->second.retryAt) return ui::ImagePtr();
    }
    if (imageQueue_.size() >= 64) return ui::ImagePtr();   // the rest is asked for again while it is on screen
    imageQueued_.insert(path);
    imageQueue_.push_back(path);
    imageWantedAt_[path] = steadyMs();
    if (!imageRunning_) {
        imageRunning_ = true;
        if (imageThread_.joinable()) imageThread_.join();
        imageThread_ = std::thread([this]() { imageWorker(); });
    }
    return ui::ImagePtr();
}

// One at a time: from the card when it is there, else one request; a downloaded picture is written once and kept (a badge never changes).
void AppRetroAchievementsSettings::imageWorker() {
    for (;;) {
        std::string path;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (imageQueue_.empty()) { imageRunning_ = false; return; }
            // What a screen asked for in the last moments goes first (the badges of the game on screen), in the order asked; the rest
            // (a picture that scrolled away, a game left behind) waits and is still fetched and kept, so it is there next time.
            auto pick = imageQueue_.begin();
            const long long now = steadyMs();
            for (auto it = imageQueue_.begin(); it != imageQueue_.end(); ++it) {
                const auto wanted = imageWantedAt_.find(*it);
                if (wanted != imageWantedAt_.end() && now - wanted->second < 1500) { pick = it; break; }
            }
            path = *pick;
            imageQueue_.erase(pick);
        }
        std::string name = path;
        std::replace(name.begin(), name.end(), '/', '_');
        const std::string file = paths_.directory + "/images/" + name;
        std::shared_ptr<::Image> decoded;
        struct stat info{};
        if (stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode)) decoded = ::Image::load(file);
        const std::shared_ptr<::Image> saved = decoded;   // the old copy stays when a stale profile picture cannot be fetched again
        if (decoded && userPicStale(path, file)) decoded.reset();
        bool permanent = false;
        if (!decoded) {
            std::atomic<bool> never{false};
            const RaHttpResult http = RaHttp::request("https://media.retroachievements.org/" + path, {}, {}, 256 * 1024, 20, never);
            if (http.status == 200 && http.body.size() > 8 && http.body.compare(0, 4, "\x89PNG") == 0) {
                SafeFileWrite::atomicWrite(file, http.body);   // a failed write only means it is fetched again next time
                decoded = ::Image::load(file);
                if (!decoded) permanent = true;                 // not a picture we can read
            } else {
                permanent = http.status >= 400 && http.status < 500 && http.status != 429;   // 404 and the like: RetroAchievements has none
            }
            if (!decoded && saved) { decoded = saved; permanent = false; }   // keep the old picture; the file stays old, so the next profile refresh asks again
        }
        std::lock_guard<std::mutex> lock(mutex_);
        imageQueued_.erase(path);
        imageWantedAt_.erase(path);
        if (decoded && decoded->valid()) {
            decoded_[path] = decoded;
            imageFailed_.erase(path);
            if (env_.invalidate) env_.invalidate();   // the screen draws the picture now, not at the next key press
        } else {
            ImageFail &f = imageFailed_[path];
            ++f.attempts;
            f.retryAt = time(nullptr) + 30;
            f.permanent = permanent;
            // A first or second failure is most likely a busy network: ask again at once, after the others in the queue, instead of
            // waiting for a screen to ask again in 30 s (which only happens on a redraw, so the picture came very late or not at all).
            if (!permanent && f.attempts < 3 && imageQueue_.size() < 64) {
                imageQueued_.insert(path);
                imageQueue_.push_back(path);
                imageWantedAt_[path] = steadyMs();
            }
        }
    }
}

// ---- One game ----------------------------------------------------------------------------------------------------------

patsgui::RaGameProgress AppRetroAchievementsSettings::gameProgress(const std::string &romPath, const std::string &core) {
    joinFinished();
    {   // the first look at a game re-reads the key file (see syncKeyFromFile)
        bool first;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            first = games_.find(romPath) == games_.end();
        }
        if (first && !gameRunning_) syncKeyFromFile();
    }
    const bool on = enabled();
    std::lock_guard<std::mutex> lock(mutex_);
    patsgui::RaGameProgress nothing;   // Unsupported
    if (!on || apiKey_.empty() || !account_.signedIn || account_.user.empty() || romPath.empty()) return nothing;
    const int console = RaGameHash::consoleFor(RaFiles::raCoreFor(core), romPath);
    if (console == 0) return nothing;
    return askGame(romPath, console, 0);
}

patsgui::RaGameProgress AppRetroAchievementsSettings::gameProgressById(long long gameId) {
    joinFinished();
    const bool on = enabled();
    std::lock_guard<std::mutex> lock(mutex_);
    patsgui::RaGameProgress nothing;   // Unsupported
    if (!on || apiKey_.empty() || !account_.signedIn || account_.user.empty() || gameId <= 0) return nothing;
    // The same table as the games found by ROM, under a key no ROM path can have; with the id known the worker skips the hash and the game list.
    return askGame("ra:" + std::to_string(gameId), 0, gameId);
}

patsgui::RaGameProgress AppRetroAchievementsSettings::peekGameById(long long gameId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = games_.find("ra:" + std::to_string(gameId));
    if (it != games_.end() && it->second.progress.phase == patsgui::RaGameProgress::Phase::Ready) return it->second.progress;
    return patsgui::RaGameProgress();
}

void AppRetroAchievementsSettings::preloadGameSets(const std::vector<long long> &gameIds) {
    joinFinished();
    std::lock_guard<std::mutex> lock(mutex_);
    if (apiKey_.empty() || !account_.signedIn || account_.user.empty()) return;
    bool any = false;
    for (long long id : gameIds) {
        const std::string key = "ra:" + std::to_string(id);
        if (id <= 0 || games_.count(key)) continue;
        GameEntry entry;
        entry.gameId = id;
        entry.cacheOnly = true;
        entry.progress.phase = patsgui::RaGameProgress::Phase::Working;
        entry.queued = true;
        games_[key] = entry;
        gameQueue_.push_back(key);
        any = true;
    }
    if (any && !gameRunning_) {
        const std::string user = account_.user, key = apiKey_;
        gameRunning_ = true;
        if (gameThread_.joinable()) gameThread_.join();
        gameThread_ = std::thread([this, user, key]() { gameWorker(user, key); });
    }
}

void AppRetroAchievementsSettings::refreshGameById(long long gameId) {
    joinFinished();
    std::lock_guard<std::mutex> lock(mutex_);
    if (apiKey_.empty() || !account_.signedIn || account_.user.empty() || gameId <= 0) return;
    const auto it = games_.find("ra:" + std::to_string(gameId));
    if (it == games_.end() || it->second.queued) return;
    it->second.queued = true;
    it->second.forceFetch = true;
    gameQueue_.push_back(it->first);
    if (!gameRunning_) {
        const std::string user = account_.user, key = apiKey_;
        gameRunning_ = true;
        if (gameThread_.joinable()) gameThread_.join();
        gameThread_ = std::thread([this, user, key]() { gameWorker(user, key); });
    }
}

patsgui::RaGameProgress AppRetroAchievementsSettings::askGame(const std::string &romPath, int console, long long gameId) {
    const long long now = time(nullptr);
    auto it = games_.find(romPath);
    if (it == games_.end()) {
        GameEntry entry;
        entry.console = console;
        entry.gameId = gameId;
        entry.progress.phase = patsgui::RaGameProgress::Phase::Working;
        entry.queued = true;
        it = games_.insert({romPath, entry}).first;
        gameQueue_.push_back(romPath);
    } else if (!it->second.queued) {
        const patsgui::RaGameProgress::Phase phase = it->second.progress.phase;
        const long long age = now - it->second.fetchedAt;
        // A known game is asked again after ten minutes (progress changes while playing); a failure is not retried for five minutes.
        if ((phase == patsgui::RaGameProgress::Phase::Ready && age > 600) || (phase == patsgui::RaGameProgress::Phase::Failed && now >= it->second.retryAfter)) {
            it->second.queued = true;
            gameQueue_.push_back(romPath);
        }
    }
    if (!gameQueue_.empty() && !gameRunning_) {
        const std::string user = account_.user, key = apiKey_;
        gameRunning_ = true;
        if (gameThread_.joinable()) gameThread_.join();
        gameThread_ = std::thread([this, user, key]() { gameWorker(user, key); });
    }
    return it->second.progress;
}

bool AppRetroAchievementsSettings::gameIdFor(int console, const std::string &hash, const std::string &key, long long &gameId, std::string &message, std::string &detail) {
    const std::string cachePath = paths_.directory + "/gamelist-" + std::to_string(console) + ".json";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = gameLists_.find(console);
        if (it != gameLists_.end()) {
            auto found = it->second.find(hash);
            gameId = found == it->second.end() ? 0 : found->second;
            return true;
        }
    }
    std::unordered_map<std::string, long long> table;
    std::string why, json;
    long long fetchedAt = 0;
    bool loaded = false;
    // The list of a console changes slowly: it is kept on the card for a week (one request and one write, then nothing).
    if (RaFiles::loadStamped(cachePath, fetchedAt, json) && time(nullptr) - fetchedAt < 7 * 24 * 3600 && RaProfile::parseGameList(json, table, why)) loaded = true;
    if (!loaded) {
        const std::string url = "https://retroachievements.org/API/API_GetGameList.php?y=" + key + "&i=" + std::to_string(console) + "&h=1&f=1";
        std::atomic<bool> never{false};
        const RaHttpResult http = RaHttp::request(url, {}, {}, 8 * 1024 * 1024, 90, never);
        if (http.status == 0) { message = "RetroAchievements could not be reached."; detail = http.error; return false; }
        if (http.status == 401 || http.status == 403) { message = "RetroAchievements did not accept the Web API key."; detail = "HTTP " + std::to_string(http.status); return false; }
        if (http.status != 200 || !RaProfile::parseGameList(http.body, table, why)) { message = why.empty() ? "The list of games could not be used." : why; detail = "HTTP " + std::to_string(http.status); return false; }
        std::string saveError;
        RaFiles::saveStamped(cachePath, time(nullptr), http.body, saveError);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = table.find(hash);
    gameId = found == table.end() ? 0 : found->second;
    gameLists_[console] = std::move(table);
    return true;
}

void AppRetroAchievementsSettings::gameWorker(std::string user, std::string key) {
    struct Wipe { std::string &s; ~Wipe() { std::fill(s.begin(), s.end(), '\0'); s.clear(); } } wipe{key};
    for (;;) {
        std::string path;
        int console = 0;
        long long gameId = 0;
        bool force = false, cacheOnly = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (gameQueue_.empty()) { gameRunning_ = false; return; }
            path = gameQueue_.front();
            gameQueue_.erase(gameQueue_.begin());
            GameEntry &e = games_[path];
            console = e.console;
            gameId = e.gameId;
            force = e.forceFetch;
            e.forceFetch = false;
            cacheOnly = e.cacheOnly;
            e.cacheOnly = false;
        }
        // `at`: when the answer was fetched (0 = now); `stillQueued`: an answer from the card is shown while the fresh one is on its way.
        auto finish = [&](patsgui::RaGameProgress progress, long long id, long long at = 0, bool stillQueued = false) {
            std::lock_guard<std::mutex> lock(mutex_);
            GameEntry &e = games_[path];
            e.progress = std::move(progress);
            e.gameId = id;
            e.fetchedAt = at ? at : time(nullptr);
            e.queued = stillQueued;
            if (env_.invalidate) env_.invalidate();   // the Achievements row appears as soon as the answer is there
        };
        auto failed = [&](const std::string &message, const std::string &detail) {
            {   // What is shown (from the card or an earlier answer) stays: a refresh that fails must not turn a good list into an error.
                std::lock_guard<std::mutex> lock(mutex_);
                GameEntry &e = games_[path];
                if (e.progress.phase == patsgui::RaGameProgress::Phase::Ready) {
                    e.queued = false;
                    e.fetchedAt = time(nullptr) - 300;   // asked again in five minutes
                    return;
                }
            }
            patsgui::RaGameProgress p;
            p.phase = patsgui::RaGameProgress::Phase::Failed;
            p.message = message;
            p.detail = detail;
            finish(p, gameId);
            // Not reached (the network comes up long after the GUI at boot): asked again after 20 s, while the game's options are open or opened again.
            // Anything else (a rejected key, an unreadable answer): not for five minutes.
            const bool network = message.find("could not be reached") != std::string::npos;
            std::lock_guard<std::mutex> lock(mutex_);
            games_[path].retryAfter = time(nullptr) + (network ? 20 : 300);
        };
        if (cacheOnly) {   // a warm-up: the saved set into memory, nothing from the network; no saved set = no entry (the first real ask makes one)
            long long cachedAt = 0;
            std::string cachedJson, cachedWhy;
            patsgui::RaGameProgress cached;
            if (RaFiles::loadStamped(RaFiles::gameCachePath(paths_, user, gameId), cachedAt, cachedJson) && RaProfile::parseGameProgress(cachedJson, cached, cachedWhy)) {
                finish(cached, gameId, cachedAt, false);
            } else {
                std::lock_guard<std::mutex> lock(mutex_);
                games_.erase(path);
            }
            continue;
        }
        if (gameId == 0) {
            std::string hash, error;
            if (!RaGameHash::hashRom(console, path, hash, error)) { failed("The ROM could not be read.", error); continue; }
            std::string message, detail;
            if (!gameIdFor(console, hash, key, gameId, message, detail)) { failed(message, detail); continue; }
            if (gameId == 0) { patsgui::RaGameProgress p; p.phase = patsgui::RaGameProgress::Phase::NoSet; finish(p, 0); continue; }
        }
        RaFiles::rememberGame(paths_, path, gameId);
        // The saved set of this game: shown at once (also after a restart, also without the network); the network is asked only when it is older than ten minutes.
        const std::string cacheFile = RaFiles::gameCachePath(paths_, user, gameId);
        if (!force) {
            long long cachedAt = 0;
            std::string cachedJson, cachedWhy;
            patsgui::RaGameProgress cached;
            if (RaFiles::loadStamped(cacheFile, cachedAt, cachedJson) && RaProfile::parseGameProgress(cachedJson, cached, cachedWhy)) {
                const long long now = time(nullptr);
                const bool fresh = cachedAt <= now + 60 && now - cachedAt < 600;
                finish(cached, gameId, cachedAt, !fresh);
                if (fresh) continue;
            }
        }
        std::atomic<bool> never{false};
        const std::string url = "https://retroachievements.org/API/API_GetGameInfoAndUserProgress.php?y=" + key + "&u=" + user + "&g=" + std::to_string(gameId);
        const RaHttpResult http = RaHttp::request(url, {}, {}, 2 * 1024 * 1024, 45, never);
        if (http.status == 0) { failed("RetroAchievements could not be reached.", http.error); continue; }
        if (http.status == 401 || http.status == 403) { failed("RetroAchievements did not accept the Web API key.", "HTTP " + std::to_string(http.status)); continue; }
        patsgui::RaGameProgress progress;
        std::string why;
        if (http.status != 200 || !RaProfile::parseGameProgress(http.body, progress, why)) { failed(why.empty() ? "The achievements could not be used." : why, "HTTP " + std::to_string(http.status)); continue; }
        {   // one small write per fetch (a few KB), kept per account; the folder is bounded
            std::string saveError;
            RaFiles::saveStamped(cacheFile, time(nullptr), http.body, saveError);
            RaFiles::pruneGameCache(paths_, 120);
        }
        finish(progress, gameId);
    }
}

// ---- The MiSTer Main ---------------------------------------------------------------------------------------------

namespace {
// Only odelot's fork has this path inside; the plain MiSTer Main does not.
constexpr const char *kRaMarker = "/media/fat/retroachievements.cfg";
}

patsgui::RaProgram AppRetroAchievementsSettings::program() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return program_;
}

void AppRetroAchievementsSettings::refreshProgram() {
    programAsked_ = true;
    joinFinished();
    if (programRunning_) return;
    programRunning_ = true;
    programThread_ = std::thread([this]() { programWorker(); });
}

// Reads the running MiSTer_gui (every process of that name, through /proc/<pid>/exe: it also opens a file that was replaced since) and the
// installed file, once each. A few MB from the card, in the background, only when asked (on show, after an install).
void AppRetroAchievementsSettings::programWorker() {
    bool foundRunning = false, runningHas = false;
    if (DIR *proc = opendir("/proc")) {
        while (dirent *entry = readdir(proc)) {
            const std::string pid = entry->d_name;
            if (pid.empty() || pid.find_first_not_of("0123456789") != std::string::npos) continue;
            if (std::atoi(pid.c_str()) == int(getpid())) continue;
            std::string comm;
            {
                std::ifstream in("/proc/" + pid + "/comm");
                std::getline(in, comm);
            }
            if (comm != "MiSTer_gui" && comm != "MiSTer") continue;
            foundRunning = true;
            if (RaFiles::fileContains("/proc/" + pid + "/exe", kRaMarker)) { runningHas = true; break; }
        }
        closedir(proc);
    }
    const bool installedHas = RaFiles::fileContains(MISTER_PAT_ROOT "/MiSTer_gui", kRaMarker);
    patsgui::RaProgram result;
    if (foundRunning) result.state = runningHas ? patsgui::RaProgram::State::Ready
                                                : installedHas ? patsgui::RaProgram::State::RestartNeeded : patsgui::RaProgram::State::Missing;
    else result.state = installedHas ? patsgui::RaProgram::State::Ready : patsgui::RaProgram::State::Missing;   // no running Main found: judge the file
    std::lock_guard<std::mutex> lock(mutex_);
    program_ = result;
    programRunning_ = false;
}

// ---- Sign-in -----------------------------------------------------------------------------------------------------

bool AppRetroAchievementsSettings::startLogin(const std::string &user, const std::string &password) {
    joinFinished();
    if (loginRunning_) return false;
    RaLoginProgress next;
    std::string problem;
    if (user.empty() || password.empty() || !RaFiles::passwordUsable(password, problem) ||
        user.find_first_of("\r\n") != std::string::npos) {
        next.state = RaLoginProgress::State::Rejected;       // nothing is sent: RetroAchievements could not use it either
        next.detail = problem.empty() ? "empty or unusable user name or password" : problem;
        std::lock_guard<std::mutex> lock(mutex_);
        login_ = next;
        return true;
    }
    next.state = RaLoginProgress::State::Working;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        login_ = next;
    }
    loginCancel_ = false;
    loginRunning_ = true;
    std::string u = user, p = password;
    loginThread_ = std::thread([this, u, p]() mutable { loginWorker(u, p); });
    return true;
}

void AppRetroAchievementsSettings::loginWorker(std::string user, std::string password) {
    struct Wipe {                      // the password does not outlive this call, whichever way it ends
        std::string &s;
        ~Wipe() { std::fill(s.begin(), s.end(), '\0'); s.clear(); }
    } wipeGuard{password};

    auto finish = [&](const RaLoginProgress &r) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            login_ = r;
        }
        loginRunning_ = false;
    };

    RaLoginProgress result;
    const RaHttpResult http = RaHttp::request(kLoginUrl, {{"r", "login2"}, {"u", user}, {"p", password}}, {}, 64 * 1024, 30, loginCancel_);
    if (http.cancelled) { finish(RaLoginProgress()); return; }
    if (http.status == 0) {
        result.state = RaLoginProgress::State::Unavailable;
        result.detail = http.error;
        finish(result);
        return;
    }
    JsonValue json;
    std::string parseError;
    if (!parseJson(http.body, json, parseError) || !json.isObject()) {
        result.state = RaLoginProgress::State::Unavailable;
        result.detail = "RetroAchievements gave an answer that could not be read (HTTP " + std::to_string(http.status) + ")";
        finish(result);
        return;
    }
    const bool success = json["Success"].type == JsonValue::Type::Bool && json["Success"].boolean;
    if (!success) {
        result.detail = json["Error"].asString("HTTP " + std::to_string(http.status));
        const bool credentialProblem = http.status == 401 || http.status == 403 || json["Code"].asString() == "invalid_credentials";
        result.state = credentialProblem ? RaLoginProgress::State::Rejected : RaLoginProgress::State::Unavailable;
        finish(result);
        return;
    }

    // Accepted. Only now does anything go to disk; the Token of the answer is not kept.
    const std::string canonical = json["User"].asString(user);
    result.user = canonical;
    result.score = json["Score"].type == JsonValue::Type::Null ? -1 : json["Score"].asInteger(-1);
    result.softcoreScore = json["SoftcoreScore"].type == JsonValue::Type::Null ? -1 : json["SoftcoreScore"].asInteger(-1);

    std::string error;
    RaFiles::AccountRecord record;
    record.user = canonical;
    record.score = result.score;
    record.softcoreScore = result.softcoreScore;
    if (!RaFiles::saveCredentials(paths_, canonical, password, error) || !RaFiles::saveAccount(paths_, record, error)) {
        result.state = RaLoginProgress::State::Failed;
        result.detail = error;
        finish(result);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        account_.signedIn = true;
        account_.user = canonical;
        account_.score = result.score;
        account_.softcoreScore = result.softcoreScore;
    }
    result.state = RaLoginProgress::State::Done;
    finish(result);
}

RaLoginProgress AppRetroAchievementsSettings::login() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return login_;
}

void AppRetroAchievementsSettings::cancelLogin() {
    loginCancel_ = true;
    std::lock_guard<std::mutex> lock(mutex_);
    if (login_.state == RaLoginProgress::State::Working) login_ = RaLoginProgress();
}

bool AppRetroAchievementsSettings::signOut(std::string &error) {
    std::lock_guard<std::mutex> lock(mutex_);
    struct stat info{};
    if (stat(paths_.config.c_str(), &info) == 0 || RaFiles::inDatabase(paths_)) {          // no file and no database: nothing to remove
        if (!RaFiles::saveCredentials(paths_, std::string(), std::string(), error)) return false;
    }
    RaFiles::forgetAccount(paths_);
    account_ = RaAccount();
    login_ = RaLoginProgress();
    return true;
}

// ---- Cores -------------------------------------------------------------------------------------------------------

const RaFiles::InstalledCore *AppRetroAchievementsSettings::installedCore(const std::string &name) const {
    for (const RaFiles::InstalledCore &c : installed_)
        if (c.name == name) return &c;
    return nullptr;
}

RaCoreSummary AppRetroAchievementsSettings::coreSummary() const {
    std::lock_guard<std::mutex> lock(mutex_);
    RaCoreSummary s;
    s.total = int(coreNames().size());
    s.installed = int(installed_.size());
    if (latest_.size() == coreNames().size()) {
        for (size_t i = 0; i < latest_.size(); ++i) {
            const RaFiles::InstalledCore *have = installedCore(coreNames()[i]);
            if (have && latest_[i].ok && (have->tag != latest_[i].tag || lower(have->sha256) != lower(latest_[i].sha256))) ++s.outdated;
        }
    }
    return s;
}

RaCoreProgress AppRetroAchievementsSettings::cores() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cores_;
}

// Fills cores_ from what is installed and what the check found. The caller holds the lock.
void AppRetroAchievementsSettings::buildReady() {
    cores_.cores.clear();
    cores_.pending = 0;
    cores_.pendingBytes = 0;
    for (size_t i = 0; i < coreNames().size(); ++i) {
        RaCoreEntry e;
        e.name = coreNames()[i];
        const Latest &latest = latest_[i];
        const RaFiles::InstalledCore *have = installedCore(e.name);
        if (have) e.installedVersion = have->tag;
        if (latest.ok) { e.latestVersion = latest.tag; e.bytes = latest.bytes; }
        if (!latest.ok) e.status = have ? RaCoreEntry::Status::UpToDate : RaCoreEntry::Status::Failed;   // cannot tell: leave an installed core alone
        else if (!have) e.status = RaCoreEntry::Status::Missing;
        else if (have->tag == latest.tag && lower(have->sha256) == lower(latest.sha256)) e.status = RaCoreEntry::Status::UpToDate;
        else e.status = RaCoreEntry::Status::UpdateAvailable;
        if (e.status == RaCoreEntry::Status::Missing || e.status == RaCoreEntry::Status::UpdateAvailable) {
            ++cores_.pending;
            cores_.pendingBytes += latest.bytes;
        }
        cores_.cores.push_back(e);
    }
    cores_.fraction = 1.0f;
    cores_.phase = RaCoreProgress::Phase::Ready;
}

bool AppRetroAchievementsSettings::startCoreCheck() {
    joinFinished();
    if (coreRunning_) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    cores_ = RaCoreProgress();
    // A check from the last ten minutes is reused: nothing is asked again (GitHub limits anonymous requests, the card is spared).
    if (latest_.size() == coreNames().size() && time(nullptr) - checkedAt_ < kCheckValidSeconds) {
        buildReady();
        return true;
    }
    cores_.phase = RaCoreProgress::Phase::Checking;
    coreCancel_ = false;
    coreRunning_ = true;
    coreThread_ = std::thread([this]() { checkWorker(); });
    return true;
}

void AppRetroAchievementsSettings::checkWorker() {
    const size_t count = coreNames().size();
    std::vector<Latest> found(count);
    int answered = 0;
    std::string abortMessage, abortDetail;

    for (size_t i = 0; i < count && abortMessage.empty(); ++i) {
        if (coreCancel_) break;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            cores_.current = coreNames()[i];
            cores_.fraction = float(i) / float(count);
        }
        const std::string url = std::string(kApiBase) + coreNames()[i] + "_MiSTer/releases/latest";
        const RaHttpResult http = RaHttp::request(url, {}, {"Accept: application/vnd.github+json"}, 256 * 1024, 30, coreCancel_);
        if (http.cancelled) break;
        if (http.status == 0) { abortMessage = "RetroAchievements could not be reached."; abortDetail = http.error; break; }
        if (http.status == 403 || http.status == 429) {
            abortMessage = "GitHub is limiting requests from this connection right now.";
            abortDetail = "HTTP " + std::to_string(http.status);
            break;
        }
        Latest &latest = found[i];
        JsonValue json;
        std::string parseError;
        if (http.status != 200 || !parseJson(http.body, json, parseError) || !json.isObject()) {
            latest.problem = "HTTP " + std::to_string(http.status);
            continue;
        }
        latest.tag = json["tag_name"].asString();
        const std::string wanted = coreNames()[i] + ".rbf";
        const JsonValue &assets = json["assets"];
        for (size_t a = 0; a < assets.items.size(); ++a) {
            const JsonValue &asset = assets.items[a];
            if (asset["name"].asString() != wanted) continue;
            latest.url = asset["browser_download_url"].asString();
            latest.bytes = uint64_t(std::max<long long>(0, asset["size"].asInteger(0)));
            const std::string digest = asset["digest"].asString();
            if (digest.compare(0, 7, "sha256:") == 0) latest.sha256 = lower(digest.substr(7));
        }
        // No checksum, no install: a download that cannot be verified is not used.
        if (latest.tag.empty() || latest.url.compare(0, std::strlen(kDownloadPrefix), kDownloadPrefix) != 0 || latest.sha256.size() != 64 ||
            latest.bytes == 0 || latest.bytes > kMaxCoreBytes) {
            latest.problem = "no verifiable release";
            continue;
        }
        latest.ok = true;
        ++answered;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (coreCancel_) {
        cores_ = RaCoreProgress();
    } else if (!abortMessage.empty() || answered == 0) {
        cores_.phase = RaCoreProgress::Phase::Failed;
        cores_.message = abortMessage.empty() ? "No RetroAchievements core could be found." : abortMessage;
        cores_.detail = abortDetail;
    } else {
        latest_ = found;
        checkedAt_ = time(nullptr);
        buildReady();
    }
    coreRunning_ = false;
}

bool AppRetroAchievementsSettings::startCoreInstall() {
    joinFinished();
    if (coreRunning_) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (cores_.phase != RaCoreProgress::Phase::Ready || cores_.pending == 0) return false;
    cores_.phase = RaCoreProgress::Phase::Installing;
    cores_.fraction = 0.0f;
    cores_.done = cores_.failed = 0;
    cores_.current.clear();
    cores_.detail.clear();
    coreCancel_ = false;
    coreRunning_ = true;
    coreThread_ = std::thread([this]() { installWorker(); });
    return true;
}

void AppRetroAchievementsSettings::cancelCores() {
    coreCancel_ = true;
    std::lock_guard<std::mutex> lock(mutex_);
    if (cores_.phase == RaCoreProgress::Phase::Checking) cores_ = RaCoreProgress();
    // An install stops after the file it is on; the page then shows what was installed.
}

void AppRetroAchievementsSettings::installWorker() {
    std::vector<size_t> todo;
    uint64_t totalBytes = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (size_t i = 0; i < cores_.cores.size(); ++i) {
            const RaCoreEntry::Status st = cores_.cores[i].status;
            if ((st == RaCoreEntry::Status::Missing || st == RaCoreEntry::Status::UpdateAvailable) && latest_[i].ok) {
                todo.push_back(i);
                totalBytes += latest_[i].bytes;
            }
        }
    }

    std::string lastFailure;
    int done = 0, failed = 0;
    uint64_t finishedBytes = 0;
    VerifiedDownloader downloader;

    auto fail = [&](size_t index, const std::string &why) {
        ++failed;
        lastFailure = coreNames()[index] + ": " + why;
        std::lock_guard<std::mutex> lock(mutex_);
        cores_.cores[index].status = RaCoreEntry::Status::Failed;
        cores_.failed = failed;
        cores_.detail = lastFailure;
    };

    struct statvfs space{};
    const bool dirOk = makeDirectories(paths_.coresDirectory);
    const bool spaceKnown = dirOk && statvfs(paths_.coresDirectory.c_str(), &space) == 0;
    const uint64_t available = spaceKnown ? uint64_t(space.f_bavail) * uint64_t(space.f_frsize) : 0;

    for (size_t index : todo) {
        if (coreCancel_) break;
        const std::string name = coreNames()[index];
        Latest latest;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            latest = latest_[index];
            cores_.current = name;
        }
        if (!dirOk) { fail(index, "the folder for the cores could not be created"); continue; }
        if (spaceKnown && available < latest.bytes + kFreeSpaceMargin) { fail(index, "not enough free space on the SD card"); continue; }

        const std::string part = paths_.coresDirectory + "/" + name + ".rbf.part";
        const std::string target = paths_.coresDirectory + "/" + name + ".rbf";
        const DownloadResult got = downloader.fetch(latest.url, part, latest.bytes + 64 * 1024, 600, coreCancel_, [&](uint64_t bytes) {
            std::lock_guard<std::mutex> lock(mutex_);
            cores_.fraction = totalBytes ? float(finishedBytes + bytes) / float(totalBytes) : 0.0f;
        });
        if (coreCancel_) { unlink(part.c_str()); break; }
        if (!got.ok()) { unlink(part.c_str()); fail(index, got.error.empty() ? "the download failed" : got.error); continue; }

        struct stat info{};
        std::string hash, hashError;
        if (stat(part.c_str(), &info) != 0 || uint64_t(info.st_size) != latest.bytes) { unlink(part.c_str()); fail(index, "the download has the wrong size"); continue; }
        if (!UpdateFiles::sha256(part, hash, hashError, &coreCancel_)) {
            unlink(part.c_str());
            if (coreCancel_) break;
            fail(index, "the download could not be checked");
            continue;
        }
        if (lower(hash) != latest.sha256) { unlink(part.c_str()); fail(index, "the download did not match its checksum"); continue; }

        // Verified: replace the old core in one step (the old file stays until now).
        if (rename(part.c_str(), target.c_str()) != 0) { unlink(part.c_str()); fail(index, "the core could not be installed"); continue; }

        RaFiles::InstalledCore record;
        record.name = name;
        record.tag = latest.tag;
        record.sha256 = latest.sha256;
        record.bytes = latest.bytes;
        std::string manifestError;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            bool replaced = false;
            for (RaFiles::InstalledCore &c : installed_)
                if (c.name == name) { c = record; replaced = true; }
            if (!replaced) installed_.push_back(record);
            cores_.cores[index].status = RaCoreEntry::Status::UpToDate;
            cores_.cores[index].installedVersion = latest.tag;
            ++done;
            cores_.done = done;
            finishedBytes += latest.bytes;
            cores_.fraction = totalBytes ? float(finishedBytes) / float(totalBytes) : 1.0f;
            if (!RaFiles::saveManifest(paths_, installed_, manifestError)) cores_.detail = manifestError;   // the core works; the list is rewritten next time
        }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    cores_.phase = RaCoreProgress::Phase::Done;
    cores_.current.clear();
    cores_.done = done;
    cores_.failed = failed;
    if (failed > 0) cores_.detail = lastFailure;
    coreRunning_ = false;
}
