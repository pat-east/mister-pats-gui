#include "GameInfoJob.h"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>

#include "DebugLog.h"
#include "LibretroIndex.h"
#include "RommClient.h"
#include "SystemCatalog.h"
#include "VerifiedDownloader.h"

namespace {
const char *kScratch = MISTER_PAT_ROOT "/game-info.part";

std::string megabytes(uint64_t bytes) { return std::to_string((bytes + 500000) / 1000000); }
}  // namespace

GameInfoJob::~GameInfoJob() {
    cancel_.store(true);
    joinWorker();
    dropArchive();
    rommImport_.cancel();
}

void GameInfoJob::joinWorker() {
    if (worker_.joinable()) worker_.join();
}

void GameInfoJob::dropArchive() { unlink(kArchive); }

void GameInfoJob::start(const GameDatabase &database, const std::vector<std::string> &systemKeys, unsigned sources,
                        const std::string &directory, const std::string &launchBoxDirectory, const std::string &rommDirectory) {
    cancel_.store(true);
    joinWorker();
    cancel_.store(false);
    directory_ = directory;
    launchBoxDirectory_ = launchBoxDirectory;
    rommDirectory_ = rommDirectory;
    rommImport_.cancel();
    sources_ = sources & (Libretro | LaunchBox | Romm);
    systems_.clear();
    wanted_.clear();
    position_ = 0;
    jobOpen_ = false;
    without_ = 0;
    libretro_ = SourceResult();
    launchBox_ = SourceResult();
    rommResult_ = SourceResult();
    rommSystems_.clear();
    rommLogin_ = romm_ ? romm_->credentials() : RommCredentials();
    rommResult_.selected = (sources_ & Romm) != 0;
    libretro_.selected = (sources_ & Libretro) != 0;
    launchBox_.selected = (sources_ & LaunchBox) != 0;
    bytes_ = 0;
    download_ = 0;
    error_.clear();

    size_t launchBoxSystems = 0;
    for (const DatabaseSystem &system : database.systems()) {
        if (system.count == 0) continue;
        if (!systemKeys.empty() && std::find(systemKeys.begin(), systemKeys.end(), system.key) == systemKeys.end()) continue;
        if (libretro_.selected) {
            const std::string platform = LibretroIndex::platformFor(system.key);
            if (platform.empty()) ++without_;
            else systems_.push_back({system.key, system.name, platform});
        }
        if (launchBox_.selected) {
            const std::string platform = LaunchBoxMetadata::platformFor(system.key);
            if (!platform.empty()) { wanted_[platform].push_back(system.key); ++launchBoxSystems; }
        }
        if (rommResult_.selected && rommLogin_.configured()) {
            RommImport::System s{system.key, system.name, {}};
            for (const std::string &path : database.pathsFor(system.key))
                if (!SystemCatalog::isSystemFile(system.key, path)) s.paths.push_back(path);
            if (!s.paths.empty()) rommSystems_.push_back(std::move(s));
        }
    }
    if (libretro_.selected && systems_.empty()) libretro_.error = "None of your systems has game information at libretro.";
    if (launchBox_.selected && launchBoxSystems == 0) {
        launchBox_.error = "None of your systems is in the LaunchBox database.";
        launchBox_.selected = false;
        sources_ &= ~unsigned(LaunchBox);
    }
    if (rommResult_.selected && (!rommLogin_.configured() || rommSystems_.empty())) {
        rommResult_.error = !rommLogin_.configured() ? "Set up your RomM server first: Settings, Game data, RomM."
                                                     : "Your game list has no games to look up at RomM.";
        rommResult_.selected = false;
        sources_ &= ~unsigned(Romm);
    }
    const bool libretroUsable = libretro_.selected && !systems_.empty();
    if (!libretroUsable && !launchBox_.selected && !rommResult_.selected) {
        error_ = !libretro_.error.empty() ? libretro_.error : !launchBox_.error.empty() ? launchBox_.error
                 : !rommResult_.error.empty() ? rommResult_.error : "No source was chosen.";
        state_ = State::Failed;
        phase_ = Phase::Done;
        return;
    }
    mkdir(directory_.c_str(), 0755);
    state_ = State::Working;
    DebugLog::info("game info: starting, sources " + std::to_string(sources_) + ", " + std::to_string(systems_.size()) + " libretro systems, " +
                   std::to_string(launchBoxSystems) + " launchbox systems, " + std::to_string(rommSystems_.size()) + " romm systems");
    if (libretroUsable) phase_ = Phase::Libretro;
    else afterLibretro();
}

void GameInfoJob::afterLibretro() {
    if (launchBox_.selected) startDownload();
    else afterLaunchBox();
}

void GameInfoJob::afterLaunchBox() {
    if (!rommResult_.selected) { end(); return; }
    phase_ = Phase::Romm;
    rommImport_.begin(rommLogin_, std::move(rommSystems_), rommDirectory_);
    rommSystems_.clear();
}

void GameInfoJob::stepRomm() {
    if (rommImport_.running()) return;
    rommResult_.ok = rommImport_.ok();
    rommResult_.systems = rommImport_.systems();
    rommResult_.games = rommImport_.games();
    rommResult_.rated = rommImport_.rated();
    rommResult_.error = rommImport_.error();
    end();
}

void GameInfoJob::startDownload() {
    struct statvfs fs {};
    mkdir(MISTER_PAT_ROOT, 0755);
    if (statvfs(MISTER_PAT_ROOT, &fs) == 0 && uint64_t(fs.f_bavail) * fs.f_frsize < kNeededBytes) {
        failLaunchBox("Not enough free space on the card (about 200 MB are needed for a moment).");
        return;
    }
    dropArchive();
    phase_ = Phase::Download;
    download_ = 0;
    bytes_ = 0;
    worker_ = std::thread([this] {
        VerifiedDownloader downloader;
        const DownloadResult result = downloader.fetch(LaunchBoxMetadata::kUrl, kArchive, 300ull * 1000 * 1000, 1800, cancel_,
                                                       [this](uint64_t bytes) { bytes_.store(bytes); });
        if (!result.ok()) downloadError_ = result.error.empty() ? "the download failed" : result.error;
        download_.store(result.ok() ? 1 : 2);
    });
}

void GameInfoJob::failLaunchBox(const std::string &why) {
    launchBox_.ok = false;
    launchBox_.error = why;
    DebugLog::warn("game info: launchbox: " + why);
    dropArchive();
    afterLaunchBox();
}

void GameInfoJob::stepDownload() {
    const int state = download_.load();
    if (state == 0) return;
    joinWorker();
    if (state == 2) {
        failLaunchBox("Could not download the LaunchBox database. Check the Internet connection.");
        DebugLog::warn("game info: download: " + downloadError_);
        return;
    }
    if (!import_.begin(kArchive, wanted_)) {
        failLaunchBox("The LaunchBox download was not readable.");
        return;
    }
    phase_ = Phase::Read;
}

void GameInfoJob::stepRead() {
    if (import_.step()) return;
    if (import_.failed()) { failLaunchBox("The LaunchBox download was damaged."); return; }
    const bool wrote = import_.finish(launchBoxDirectory_);
    launchBox_.ok = wrote;
    launchBox_.systems = import_.systems();
    launchBox_.games = import_.games();
    launchBox_.rated = import_.rated();
    if (!wrote) launchBox_.error = import_.error().empty() ? "Could not save the LaunchBox information." : import_.error();
    DebugLog::info("game info: launchbox: " + std::to_string(import_.games()) + " games, " + std::to_string(import_.rated()) + " rated, " +
                   std::to_string(import_.rewritten()) + " files written");
    dropArchive();
    afterLaunchBox();
}

void GameInfoJob::end() {
    phase_ = Phase::Done;
    const bool any = libretro_.ok || launchBox_.ok || rommResult_.ok;
    if (any) {
        state_ = State::Done;
    } else {
        state_ = State::Failed;
        error_ = !rommResult_.error.empty() ? rommResult_.error
                 : !launchBox_.error.empty() ? launchBox_.error
                 : !libretro_.error.empty() ? libretro_.error
                                            : "Could not download game information. Check the Internet connection.";
    }
    DebugLog::info("game info: done, libretro " + std::to_string(libretro_.systems) + " systems, launchbox " + std::to_string(launchBox_.systems) +
                   " systems, romm " + std::to_string(rommResult_.systems) + " systems");
}

void GameInfoJob::step() {
    if (state_ != State::Working) return;
    switch (phase_) {
        case Phase::Download: stepDownload(); return;
        case Phase::Read: stepRead(); return;
        case Phase::Romm: stepRomm(); return;
        case Phase::Done: return;
        case Phase::Libretro: break;
    }
    if (position_ >= systems_.size()) {
        libretro_.ok = libretro_.systems > 0;
        if (!libretro_.ok) libretro_.error = "Could not download game information. Check the Internet connection.";
        afterLibretro();
        return;
    }
    const Entry &entry = systems_[position_];
    if (!jobOpen_) {
        job_ = LibretroMetadata::begin(entry.key, entry.platform, directory_);
        jobOpen_ = true;
    }
    if (LibretroMetadata::step(job_, downloader_, kScratch)) return;   // more fields of this system follow
    if (LibretroMetadata::wrote(job_)) {
        ++libretro_.systems;
    } else {   // libretro has no files for it (disc systems), or the download failed
        ++without_;
        DebugLog::warn("game info: " + entry.name + ": " + job_.error);
    }
    jobOpen_ = false;
    ++position_;
}

void GameInfoJob::cancel() {
    if (state_ != State::Working) return;
    cancel_.store(true);
    joinWorker();
    dropArchive();
    rommImport_.cancel();
    error_ = "Stopped. The game information already saved was kept.";
    state_ = State::Failed;
    phase_ = Phase::Done;
}

float GameInfoJob::progress() const {
    if (state_ == State::Done) return 1.0f;
    // Libretro first, the LaunchBox download and its reading after it, RomM last. Weights: libretro is quick next to the archive; RomM
    // is a few pages per platform.
    const bool lib = libretro_.selected && !systems_.empty(), box = launchBox_.selected, romm = rommResult_.selected;
    const float wLib = !lib ? 0.0f : (box || romm) ? 0.1f : 1.0f;
    const float wRomm = !romm ? 0.0f : box ? 0.3f : 1.0f - wLib;
    const float wDownload = !box ? 0.0f : (1.0f - wLib - wRomm) * 0.5f;
    const float wRead = !box ? 0.0f : 1.0f - wLib - wRomm - wDownload;
    const bool pastLaunchBox = phase_ == Phase::Romm || phase_ == Phase::Done;
    float done = 0.0f;
    if (lib) {
        const size_t fields = LibretroMetadata::fields().size();
        const float inLibretro = phase_ == Phase::Libretro ? float(position_ * fields + (jobOpen_ ? job_.next : 0)) / float(systems_.size() * fields) : 1.0f;
        done += wLib * inLibretro;
    }
    if (box) {
        if (phase_ == Phase::Download) {
            done += wDownload * std::min(1.0f, float(double(bytes_.load()) / double(LaunchBoxMetadata::kExpectedBytes)));
        } else if (phase_ == Phase::Read) {
            done += wDownload + wRead * import_.progress();
        } else if (pastLaunchBox) {
            done += wDownload + wRead;
        }
    }
    if (romm) {
        if (phase_ == Phase::Romm) done += wRomm * rommImport_.progress();
        else if (phase_ == Phase::Done) done += wRomm;
    }
    return std::min(1.0f, done);
}

std::string GameInfoJob::statusLine() const {
    switch (state_) {
        case State::Working:
            switch (phase_) {
                case Phase::Libretro:
                    return position_ < systems_.size() ? "Loading game information for " + systems_[position_].name + "\xE2\x80\xA6" : "Finishing\xE2\x80\xA6";
                case Phase::Download:
                    return "Downloading the LaunchBox database, " + megabytes(bytes_.load()) + " of about " +
                           megabytes(LaunchBoxMetadata::kExpectedBytes) + " MB\xE2\x80\xA6";
                case Phase::Read: return "Reading the LaunchBox database\xE2\x80\xA6";
                case Phase::Romm: return rommImport_.statusLine();
                default: return "Finishing\xE2\x80\xA6";
            }
        case State::Done: {
            std::string text;
            if (libretro_.ok) text = "Libretro: " + std::to_string(libretro_.systems) + (libretro_.systems == 1 ? " system" : " systems");
            if (launchBox_.ok) text += std::string(text.empty() ? "" : ", ") + "LaunchBox: " + std::to_string(launchBox_.systems) + (launchBox_.systems == 1 ? " system" : " systems");
            if (rommResult_.ok) text += std::string(text.empty() ? "" : ", ") + "RomM: " + std::to_string(rommResult_.systems) + (rommResult_.systems == 1 ? " system" : " systems");
            return text;
        }
        case State::Failed: return error_;
        default: return std::string();
    }
}
