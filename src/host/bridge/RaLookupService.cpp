#include "bridge/RaLookupService.h"

#include <ctime>
#include <unistd.h>

#include "api/JsonWriter.h"
#include "bridge/RaAnswer.h"
#include "bridge/settings/RaGameHash.h"

namespace apigui {

namespace {
constexpr size_t kMaxQueued = 4;
constexpr long long kRefreshPause = 30;   // a set fetched this recently is not asked again

std::string plain(const std::string &phase, const std::string &message = std::string()) {
    api::JsonWriter j;
    j.beginObject().key("phase").value(phase);
    if (!message.empty()) j.key("message").value(message);
    j.endObject();
    return j.str();
}
}  // namespace

RaLookupService::RaLookupService(const RaFiles::Paths &paths, std::function<bool()> enabled, RaLookup::Http http)
    : paths_(paths), enabled_(std::move(enabled)), http_(std::move(http)) {}

RaLookupService::~RaLookupService() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

std::string RaLookupService::answer(const std::string &core, const std::string &rom, bool refresh) {
    std::string saved;
    long long fetchedAt = 0;
    const bool have = savedAchievements(paths_, rom, saved, &fetchedAt);
    const int console = core.empty() ? 0 : RaGameHash::consoleFor(RaFiles::raCoreFor(core), rom);
    RaFiles::AccountRecord account;
    const bool possible = console != 0 && enabled_() && !RaFiles::loadApiKey(paths_).empty() && RaFiles::loadAccount(paths_, account) && !account.user.empty();

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(rom);
    bool queued = it != jobs_.end() && it->second.queued;
    const long long now = time(nullptr);
    bool start = false;
    if (possible && !queued) {
        if (refresh) start = !have || now - fetchedAt >= kRefreshPause;
        else if (!have) {
            // "notFound" stands for ten minutes, a failure for twenty seconds (the network may just have come up).
            start = it == jobs_.end() || it->second.phase.empty() || now - it->second.finishedAt >= (it->second.phase == "notFound" ? 600 : 20);
        }
    }
    if (start && queue_.size() < kMaxQueued) {
        Job &job = jobs_[rom];
        job = Job();
        job.console = console;
        job.queued = true;
        queue_.push_back(rom);
        queued = true;
        if (!thread_.joinable()) thread_ = std::thread([this]() { run(); });
        wake_.notify_all();
        it = jobs_.find(rom);
    }
    if (have) {
        if (queued) saved.insert(saved.size() - 1, ",\"refreshing\":true");
        return saved;
    }
    if (queued) return plain("searching");
    if (!possible) return plain("unsupported");
    if (it != jobs_.end() && !it->second.phase.empty()) return plain(it->second.phase, it->second.message);
    return plain("searching");   // the queue is full: asked again
}

void RaLookupService::run() {
#ifdef __linux__
    if (nice(10) == -1) {}   // this thread only (and the curl it starts): the running core's MiSTer program comes first
#endif
    for (;;) {
        std::string rom;
        int console = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this]() { return stop_ || !queue_.empty(); });
            if (stop_) return;
            rom = queue_.front();
            queue_.pop_front();
            console = jobs_[rom].console;
        }
        look(rom, console);
    }
}

void RaLookupService::look(const std::string &rom, int console) {
    auto finish = [&](const std::string &phase, const std::string &message) {
        std::lock_guard<std::mutex> lock(mutex_);
        Job &job = jobs_[rom];
        job.queued = false;
        job.phase = phase;
        job.message = message;
        job.finishedAt = time(nullptr);
    };
    RaFiles::AccountRecord account;
    const std::string key = RaFiles::loadApiKey(paths_);
    if (key.empty() || !RaFiles::loadAccount(paths_, account) || account.user.empty()) { finish("failed", "RetroAchievements is not set up."); return; }
    long long gameId = RaFiles::rememberedGame(paths_, rom);
    std::string message, detail;
    if (gameId <= 0) {
        std::string hash, error;
        if (!RaGameHash::hashRom(console, rom, hash, error)) { finish("failed", "The ROM could not be read."); return; }
        std::unordered_map<std::string, long long> table;
        if (!RaLookup::gameList(paths_, console, key, http_, stop_, table, message, detail)) { finish("failed", message); return; }
        const auto found = table.find(hash);
        if (found == table.end()) { finish("notFound", ""); return; }
        gameId = found->second;
    }
    patsgui::RaGameProgress progress;
    if (!RaLookup::fetchProgress(paths_, account.user, key, gameId, http_, stop_, progress, message, detail)) { finish("failed", message); return; }
    RaFiles::rememberGame(paths_, rom, gameId);
    std::string body;
    if (progress.phase == patsgui::RaGameProgress::Phase::NoSet) finish("notFound", "");
    else if (!savedAchievements(paths_, rom, body)) finish("failed", "The achievements could not be saved.");   // else every GET would fetch again
    else finish("", "");
}

}  // namespace apigui
