#include "ArcadeScan.h"

#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace {

constexpr size_t kBatchPerStep = 8;

// Directories *listed* per step while still discovering .mra files — bounded independently of
// kBatchPerStep, and deliberately small: a real library's _Arcade tree can hold hundreds of
// manufacturer/genre subfolders (see ArcadeScan.h), and listing all of them in one unbroken
// burst is exactly what blocked the UI for a noticeable moment on real hardware before this was
// paced — see docs/ARCADE.md.
constexpr size_t kDirsPerStep = 6;

bool hasMraSuffix(const std::string &s) {
    const char *suffix = ".mra";
    const size_t n = std::strlen(suffix);
    return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, suffix) == 0;
}

} // namespace

void ArcadeScan::start(const std::vector<std::string> &roots,
                       const std::vector<std::string> &romSearchOrder,
                       size_t maxWorkingEntries) {
    state_ = State::Idle;
    pendingDirs_.clear();
    files_.clear();
    entries_.clear();
    position_ = 0;
    maxWorkingEntries_ = maxWorkingEntries;
    workingFound_ = 0;
    cacheHits_ = cacheMisses_ = 0;
    cacheSaved_ = false;
    MraFile::keepZipLists(true);
    if (!cachePath_.empty() && !skipVerification_) cache_.load(cachePath_);

    const std::vector<std::string> mounted = roots.empty() ? MraFile::mountedRoots() : roots;
    gameSearchRoots_ =
        romSearchOrder.empty() ? MraFile::misterGameSearchOrder(mounted) : romSearchOrder;

    for (const std::string &root : mounted)
        for (const std::string &folder : MraFile::arcadeFolders()) pendingDirs_.push_back(root + "/" + folder);

    state_ = pendingDirs_.empty() ? State::Done : State::Discovering;
    if (state_ == State::Done) MraFile::keepZipLists(false);
}

void ArcadeScan::discoverBatch() {
    for (size_t i = 0; i < kDirsPerStep && !pendingDirs_.empty(); ++i) {
        // Order among siblings does not matter — an explicit stack instead of recursion is
        // what makes this resumable one directory at a time across frames.
        const std::string dir = pendingDirs_.back();
        pendingDirs_.pop_back();

        DIR *d = opendir(dir.c_str());
        if (!d) continue;

        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.empty() || name[0] == '.') continue;

            const std::string full = dir + "/" + name;
            struct stat st {};
            if (stat(full.c_str(), &st) != 0) continue;

            if (S_ISDIR(st.st_mode)) {
                // cores holds large .rbf files this walk has no reason to even stat, media
                // holds artwork, and _Organized is the Arcade Organizer's tree of links to the
                // very same .mra files — walking it would list every game twice.
                if (name == "cores" || name == "media" || name == "_Organized") continue;
                pendingDirs_.push_back(full);
            } else if (S_ISREG(st.st_mode) && hasMraSuffix(name)) {
                files_.push_back(full);
            }
        }
        closedir(d);
    }
}

void ArcadeScan::step() {
    if (state_ == State::Discovering) {
        discoverBatch();
        if (pendingDirs_.empty()) state_ = files_.empty() ? State::Done : State::Scanning;
        if (state_ == State::Done) MraFile::keepZipLists(false);
        return;
    }

    if (state_ != State::Scanning) return;

    for (size_t i = 0; i < kBatchPerStep && position_ < files_.size() &&
                        (!maxWorkingEntries_ || workingFound_ < maxWorkingEntries_);
         ++i, ++position_) {
        ArcadeEntry entry;
        if (MraFile::parse(files_[position_], entry)) {
            if (skipVerification_) {
                MraFile::describeRom(entry);
            } else {
                const std::string fingerprint = cachePath_.empty() ? std::string() : MraFile::fingerprint(entry, gameSearchRoots_);
                if (!fingerprint.empty() && cache_.lookup(entry, fingerprint)) {
                    MraFile::describeRom(entry);
                    ++cacheHits_;
                } else {
                    MraFile::resolveCore(entry);
                    MraFile::resolveRom(entry, gameSearchRoots_);
                    if (!fingerprint.empty()) cache_.store(entry, fingerprint);
                    ++cacheMisses_;
                }
            }
            if (maxWorkingEntries_ && (skipVerification_ || entry.mightWork())) ++workingFound_;
            entries_.push_back(std::move(entry));
        }
    }

    if (position_ >= files_.size() ||
        (maxWorkingEntries_ && workingFound_ >= maxWorkingEntries_)) state_ = State::Done;

    // Only a complete check is kept: one that stopped early knows nothing about the games it did not reach.
    if (state_ == State::Done) MraFile::keepZipLists(false);
    if (state_ == State::Done && !cacheSaved_ && !cachePath_.empty() && !skipVerification_ && position_ >= files_.size()) {
        cacheSaved_ = true;
        cache_.save(cachePath_);
    }
}

float ArcadeScan::progress() const {
    if (state_ == State::Done) return 1.0f;
    if (state_ == State::Discovering) return 0.0f;
    if (files_.empty()) return 1.0f;
    return float(position_) / float(files_.size());
}

std::string ArcadeScan::statusLine() const {
    char buffer[128];
    if (state_ == State::Discovering) {
        std::snprintf(buffer, sizeof(buffer), "Searching Arcade folders… %zu game files found",
                      files_.size());
        return buffer;
    }
    std::snprintf(buffer, sizeof(buffer), "Checking Arcade game %zu of %zu", position_,
                  files_.size());
    return buffer;
}
