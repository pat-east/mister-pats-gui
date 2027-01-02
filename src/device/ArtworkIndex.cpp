#include "ArtworkIndex.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <dirent.h>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

#include "DebugLog.h"
#include "GameFolders.h"
#include "db/Cache.h"

namespace {

// About 25 MB at the worst; a library of this kind is normally a tenth of that.
constexpr size_t kMaxNames = 300000;
// Pause after each directory that was read, to keep the reads gentle on the storage.
constexpr useconds_t kPauseBetweenDirectoriesUs = 50 * 1000;
// In the cache database: one entry per directory, its names separated by '/', which no file name holds.
constexpr const char *kCacheName = "artwork-index";

std::string stripTrailingSlashes(std::string path) {
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    return path;
}

// exFAT ignores case, so names are compared in lower case. A name with anything outside ASCII
// is left to the file system, which folds case with its own table; returns false for those.
bool foldName(const std::string &name, std::string &folded) {
    folded.clear();
    folded.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 0x80) return false;
        folded.push_back(char(c >= 'A' && c <= 'Z' ? c + 32 : c));
    }
    return true;
}

} // namespace

ArtworkIndex &ArtworkIndex::instance() {
    static ArtworkIndex index;
    return index;
}

ArtworkIndex::~ArtworkIndex() { stopWorker(); }

void ArtworkIndex::stopWorker() {
    generation_.fetch_add(1); // tells a running scan to stop
    if (worker_.joinable()) worker_.join();
}

void ArtworkIndex::clear() {
    stopWorker();
    std::lock_guard<std::mutex> lock(mutex_);
    directories_.clear();
    names_ = 0;
}

void ArtworkIndex::build(const std::vector<std::string> &directories, bool persistWhenDone) {
    clear();
    scan(directories, generation_.load(), persistWhenDone);
}

void ArtworkIndex::buildAsync(std::vector<std::string> directories) {
    clear();
    const unsigned generation = generation_.load();
    try {
        worker_ = std::thread([this, directories = std::move(directories), generation] {
            scan(directories, generation, true);
        });
    } catch (...) {
        // No thread: leave the index empty; every answer stays "Unknown".
    }
}

bool ArtworkIndex::loadPersistent(const std::vector<std::string> &expectedDirectories) {
    clear();

    std::unordered_set<std::string> expected;
    for (const std::string &directory : expectedDirectories)
        expected.insert(stripTrailingSlashes(directory));

    std::unordered_map<std::string, std::unordered_set<std::string>> loaded;
    size_t count = 0;
    for (const db::cache::Item &item : db::cache::all(kCacheName)) {
        if (!expected.count(item.key)) return false;
        std::unordered_set<std::string> &names = loaded[item.key];
        std::istringstream input(item.value);
        for (std::string name; std::getline(input, name, '/');) {
            if (++count > kMaxNames) return false;
            names.insert(std::move(name));
        }
    }
    if (loaded.empty()) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        directories_ = std::move(loaded);
        names_ = count;
    }
    DebugLog::info("artwork index: loaded persistent index, names=" + std::to_string(count));
    return true;
}

bool ArtworkIndex::persistNow() const { return !scanning_ && savePersistent() && db::cache::persist(); }

bool ArtworkIndex::savePersistent() const {
    std::vector<db::cache::Item> items;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto &directory : directories_) {
            // Sorted, so that a directory that did not change is the same text and is not written again.
            std::vector<std::string> sorted(directory.second.begin(), directory.second.end());
            std::sort(sorted.begin(), sorted.end());
            std::string names;
            for (const std::string &name : sorted) {
                if (!names.empty()) names += '/';
                names += name;
            }
            items.push_back({directory.first, std::string(), std::move(names)});
        }
    }
    return db::cache::replace(kCacheName, items);
}

void ArtworkIndex::scan(const std::vector<std::string> &directories, unsigned generation,
                        bool persistWhenDone) {
    struct ScanFlag {
        std::atomic<bool> &flag;
        explicit ScanFlag(std::atomic<bool> &f) : flag(f) { flag = true; }
        ~ScanFlag() { flag = false; }
    } scanFlag(scanning_);
    const auto started = std::chrono::steady_clock::now();
    size_t scanned = 0;
    bool full = false;
    for (const std::string &raw : directories) {
        if (generation_.load() != generation) return;
        const std::string directory = stripTrailingSlashes(raw);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (directories_.count(directory)) continue;
        }
        DIR *handle = opendir(directory.c_str());
        if (!handle) {
            // No picture of this system on the SD card yet: known to be empty, so no name in it has to be asked for.
            if (errno == ENOENT && gamefolders::below(directory, gamefolders::detail::mirrorRoot())) {
                std::lock_guard<std::mutex> lock(mutex_);
                if (generation_.load() != generation) return;
                directories_[directory];
            }
            continue;
        }
        std::unordered_set<std::string> names;
        while (dirent *entry = readdir(handle)) {
            const std::string name = entry->d_name;
            if (name == "." || name == "..") continue;
            std::string folded;
            if (foldName(name, folded)) names.insert(std::move(folded));
        }
        closedir(handle);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (generation_.load() != generation) return;
            if (names_ + names.size() > kMaxNames) {
                full = true; // stop here; directories not indexed are asked the slow way
                break;
            }
            names_ += names.size();
            directories_[directory] = std::move(names);
        }
        ++scanned;
        usleep(kPauseBetweenDirectoriesUs);
    }

    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    size_t total = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        total = names_;
    }
    char message[160];
    std::snprintf(message, sizeof(message),
                  "artwork index: directories=%zu names=%zu elapsed-ms=%lld%s", scanned, total, ms,
                  full ? " (limit reached)" : "");
    DebugLog::info(message);
    if (persistWhenDone && generation_.load() == generation) {
        if (savePersistent()) DebugLog::info("artwork index: persistent index saved");
        else DebugLog::info("artwork index: could not save persistent index");
    }
}

void ArtworkIndex::refresh(const std::vector<std::string> &directories) {
    for (const std::string &raw : directories) {
        if (scanning_) return;
        const unsigned generation = generation_.load();
        const std::string directory = stripTrailingSlashes(raw);
        std::unordered_set<std::string> names;
        DIR *handle = opendir(directory.c_str());
        if (handle) {
            while (dirent *entry = readdir(handle)) {
                std::string folded;
                if (foldName(entry->d_name, folded) && folded != "." && folded != "..") names.insert(std::move(folded));
            }
            closedir(handle);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (generation_.load() != generation) return;
        const auto found = directories_.find(directory);
        if (found != directories_.end()) {
            names_ -= found->second.size();
            directories_.erase(found);
        }
        if (!handle || names_ + names.size() > kMaxNames) continue;
        names_ += names.size();
        directories_[directory] = std::move(names);
    }
}

ArtworkIndex::Presence ArtworkIndex::lookup(const std::string &filePath) const {
    const size_t slash = filePath.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= filePath.size()) return Presence::Unknown;
    std::string folded;
    if (!foldName(filePath.substr(slash + 1), folded)) return Presence::Unknown;
    const std::string directory = stripTrailingSlashes(filePath.substr(0, slash));

    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = directories_.find(directory);
    if (found == directories_.end()) return Presence::Unknown;
    return found->second.count(folded) ? Presence::Present : Presence::Absent;
}

void ArtworkIndex::noteFile(const std::string &filePath) {
    const size_t slash = filePath.find_last_of('/');
    if (slash == std::string::npos || slash + 1 >= filePath.size()) return;
    std::string folded;
    if (!foldName(filePath.substr(slash + 1), folded)) return;
    const std::string directory = stripTrailingSlashes(filePath.substr(0, slash));

    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = directories_.find(directory);
    if (found != directories_.end() && found->second.insert(folded).second) ++names_;
}
