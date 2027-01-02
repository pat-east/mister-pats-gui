#include "ImageCache.h"

#include "ArtworkIndex.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <time.h>
#include <utility>
#include <unistd.h>

#include "DebugLog.h"

namespace {

// How long a miss sticks before it is worth trying again. Long enough that scrolling past a
// game with genuinely no artwork does not retry it every frame; short enough that a drive
// still settling right after boot recovers within a few seconds rather than for the rest of
// the session. ~3 s at the app's ~30 fps frame pace.
constexpr uint64_t kFailureRetryTicks = 90;
constexpr size_t kMaxQueuedArtwork = 32;
// A queued request that was last asked for this many frames before the newest request is obsolete: its tile is no longer
// on screen (a letter jump, a tab switch). A tile that is still visible asks again on every redraw, which happens at least
// every time a picture arrives (a few frames), so it always stays newer than this.
constexpr uint64_t kStaleTicks = 3;
// Leave breathing room for the MiSTer's CPU and storage while a user scrolls through
// artwork-heavy views. Decodes still happen off the render thread, but the worker won't
// immediately start another image as soon as one finishes. Keep a 50 ms pause between covers.
constexpr useconds_t kArtworkWorkerPauseUs = 50000;

int64_t monotonicMs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

bool isBmp(const std::string &path) {
    return path.size() >= 4 && path.compare(path.size() - 4, 4, ".bmp") == 0;
}

std::string candidateKeyPrefix(const std::vector<std::string> &candidates) {
    std::string key;
    for (const std::string &candidate : candidates) {
        key += std::to_string(candidate.size());
        key += ':';
        key += candidate;
        key += '\x1e';
    }
    return key;
}

} // namespace

ImageCache::ImageCache(size_t maxEntries, size_t maxBytes)
    : maxEntries_(maxEntries), maxBytes_(maxBytes) {
    semaphoreReady_ = sem_init(&workReady_, 0, 0) == 0;
    if (!semaphoreReady_) workerUnavailable_ = true;
}

ImageCache::~ImageCache() {
    {
        std::lock_guard<std::mutex> lock(workMutex_);
        stopping_ = true;
        workQueue_.clear();
    }
    if (semaphoreReady_) sem_post(&workReady_);
    if (worker_.joinable()) worker_.join();
    if (semaphoreReady_) sem_destroy(&workReady_);
}

void ImageCache::beginFrame(int budgetMs) {
    ++tick_;
    budgetMs_ = budgetMs;
    decodedMs_ = 0;

    std::vector<Completed> ready;
    {
        std::lock_guard<std::mutex> lock(workMutex_);
        ready.swap(completed_);
        for (const Completed &item : ready) pending_.erase(item.key);

        // Queued requests stay: the GUI redraws only when something changed, so it does not ask again on every frame.
        // Obsolete ones (a letter jump or a tab switch left them behind) are dropped by age when the worker picks the
        // next one, see workerLoop(). In-flight file I/O is never cancelled underneath the decoder.
    }
    for (Completed &item : ready) {
        const auto previous = entries_.find(item.key);
        const bool alreadyFailed = previous != entries_.end() && previous->second.failed;
        Entry entry;
        entry.lastUsed = tick_;
        entry.failedAtTick = tick_;
        if (item.image && item.image->valid()) {
            entry.image = std::move(item.image);
        } else {
            entry.failed = true;
        }
        const bool loaded = bool(entry.image);
        try {
            const bool storedImage = storeEntry(item.key, std::move(entry));
            // A missing or unreadable picture also ends a visible loading placeholder.
            // Notify the UI once for that miss, but not on every timed retry.
            if (storedImage || (!loaded && !alreadyFailed)) ++generation_;
        } catch (...) {
            // Under memory pressure, discard this completed image instead of letting an
            // allocation exception escape into the frame loop.
        }
    }
    evictIfNeeded();
}

void ImageCache::evictIfNeeded() {
    while (entries_.size() > maxEntries_ || cachedBytes_ > maxBytes_) {
        char message[128];
        std::snprintf(message, sizeof(message),
                      "image cache: evicting entry (size=%zu, bytes=%zu)",
                      entries_.size(), cachedBytes_);
        DebugLog::warn(message);
        auto oldest = entries_.begin();
        for (auto it = entries_.begin(); it != entries_.end(); ++it)
            if (it->second.lastUsed < oldest->second.lastUsed) oldest = it;
        cachedBytes_ -= oldest->second.bytes;
        entries_.erase(oldest);
    }
}

bool ImageCache::storeEntry(const std::string &key, Entry entry) {
    if (entry.image)
        entry.bytes = size_t(entry.image->width()) * size_t(entry.image->height()) *
                      sizeof(uint32_t);

    auto current = entries_.find(key);
    if (current != entries_.end()) {
        cachedBytes_ -= current->second.bytes;
        current->second = std::move(entry);
        cachedBytes_ += current->second.bytes;
    } else {
        auto inserted = entries_.emplace(key, std::move(entry));
        if (!inserted.second) return false;
        cachedBytes_ += inserted.first->second.bytes;
    }
    evictIfNeeded();
    const auto stored = entries_.find(key);
    return stored != entries_.end() && bool(stored->second.image);
}

ImagePtr ImageCache::get(const std::string &path, int width, int height, bool resize) {
    if (path.empty() || width <= 0 || height <= 0) return nullptr;

    try {
    const std::string key = resize
                                ? path + "@" + std::to_string(width) + "x" + std::to_string(height)
                                : path + "@native";

    auto it = entries_.find(key);
    if (it != entries_.end()) {
        const bool staleFailure =
            it->second.failed && tick_ - it->second.failedAtTick >= kFailureRetryTicks;
        if (!staleFailure) {
            it->second.lastUsed = tick_;
            return it->second.failed ? nullptr : it->second.image;
        }
    }

    // Decode only while this frame has not spent its decoding allowance yet.
    if (decodedMs_ >= budgetMs_) return nullptr;
    const int64_t startedAt = monotonicMs();

    Entry entry;
    entry.lastUsed = tick_;

    // Candidate lists can include several old ROM-version names. Missing paths should be a
    // cheap lookup, not a decoder failure followed by the recovery delay below.
    ImagePtr source = access(path.c_str(), F_OK) == 0 ? Image::load(path) : nullptr;

    if (!source || !source->valid()) {
        // A drive touched for the first time this session can lose an early read even though
        // the file is genuinely there — a debug build that happened to add a few ms of
        // incidental delay around this exact call made the failure stop reproducing. One
        // short, deliberate pause and a retry turns that into nothing anyone sees, rather
        // than depending on logging (or anything else) to accidentally provide the delay.
        if (access(path.c_str(), F_OK) == 0) {
            usleep(5000);
            source = Image::load(path);
        }
    }

    if (!source || !source->valid()) {
        entry.failed = true;
        entry.failedAtTick = tick_;
    } else {
        // Fit inside the box without distorting: whichever side is relatively longer
        // determines the scale.
        int targetW = width;
        int targetH = height;
        if (long(source->width()) * height > long(source->height()) * width)
            targetH = std::max(1, int(long(source->height()) * width / source->width()));
        else
            targetW = std::max(1, int(long(source->width()) * height / source->height()));

        entry.image = resize ? source->scaledTo(targetW, targetH) : source;
        if (!entry.image) { entry.failed = true; entry.failedAtTick = tick_; }
    }

    decodedMs_ += monotonicMs() - startedAt;

    const bool failed = entry.failed;
    ImagePtr result = entry.image;
    if (!failed) ++generation_;
    storeEntry(key, std::move(entry));  // replaces an expired miss and enforces the RAM budget

    return failed ? nullptr : result;
    } catch (...) {
        // Cache bookkeeping or a resize can fail under memory pressure. Treat that like an
        // artwork miss so a cover can never take down the render loop or splash screen.
        return nullptr;
    }
}

ImagePtr ImageCache::get(const std::string &path, const std::string &fallback, int width,
                         int height) {
    if (ImagePtr image = get(path, width, height, !isBmp(path))) return image;
    if (fallback.empty()) return nullptr;
    return get(fallback, width, height, !isBmp(fallback));
}

ImagePtr ImageCache::requestAsync(const std::string &path, const std::string &fallback,
                                  int width, int height, bool priority) {
    std::vector<std::string> candidates;
    if (!path.empty()) candidates.push_back(path);
    if (!fallback.empty() && fallback != path) candidates.push_back(fallback);
    return requestAsyncCandidates(candidates, width, height, priority);
}

ImagePtr ImageCache::requestAsyncCandidates(const std::vector<std::string> &candidates,
                                           int width, int height, bool priority) {
    try {
    if (candidates.empty() || width <= 0 || height <= 0) return nullptr;
    std::string key = candidateKeyPrefix(candidates);
    if (isBmp(candidates.front())) key += "@native";
    else key += "@" + std::to_string(width) + "x" + std::to_string(height);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        // A successful fallback is a stable cache hit. Retrying the missing preferred file
        // on a timer repeatedly decodes the same fallback and replaces its ImagePtr, which
        // makes resting grid tiles repaint. Artwork updates already invalidate this key.
        const bool shouldRetry = it->second.failed &&
                                 tick_ - it->second.failedAtTick >= kFailureRetryTicks;
        if (!shouldRetry) {
            it->second.lastUsed = tick_;
            return it->second.failed ? nullptr : it->second.image;
        }
    }

    // Do not make thread creation part of application startup. If the system cannot create a
    // worker, preserve the old loading path rather than leaving covers permanently blank.
    if (workerUnavailable_ || workerFailed_.load() || !semaphoreReady_) {
        workerUnavailable_ = true;
        for (const std::string &candidate : candidates) {
            if (ImagePtr image = get(candidate, width, height, !isBmp(candidate))) return image;
        }
        return nullptr;
    }
    if (!workerStarted_) {
        try {
            worker_ = std::thread([this]() noexcept {
                try {
                    workerLoop();
                } catch (...) {
                    // A worker infrastructure exception must never escape the thread entry
                    // point. The render thread notices and falls back to synchronous loading.
                    workerFailed_.store(true);
                }
            });
            workerStarted_ = true;
        } catch (...) {
            workerUnavailable_ = true;
            for (const std::string &candidate : candidates) {
                if (ImagePtr image = get(candidate, width, height, !isBmp(candidate))) return image;
            }
            return nullptr;
        }
    }

    Work work{key, candidates, width, height, tick_};
    {
        std::lock_guard<std::mutex> lock(workMutex_);
        if (!pending_.insert(key).second) {
            // Already waiting (or being decoded): asking again keeps a still-visible tile from going stale.
            for (Work &queued : workQueue_)
                if (queued.key == key) { queued.tick = tick_; break; }
        } else {
            if (workQueue_.size() >= kMaxQueuedArtwork) {
                // Full: the request that was asked for longest ago goes.
                auto oldest = workQueue_.begin();
                for (auto it = workQueue_.begin(); it != workQueue_.end(); ++it)
                    if (it->tick < oldest->tick) oldest = it;
                pending_.erase(oldest->key);
                workQueue_.erase(oldest);
            }
            try {
                if (priority) workQueue_.push_front(std::move(work));
                else workQueue_.push_back(std::move(work));
            } catch (...) {
                pending_.erase(key);
                throw;
            }
            if (sem_post(&workReady_) != 0) {
                pending_.erase(key);
                for (auto it = workQueue_.begin(); it != workQueue_.end(); ++it) {
                    if (it->key == key) {
                        workQueue_.erase(it);
                        break;
                    }
                }
            }
        }
    }
    return nullptr;
    } catch (...) {
        // Requests are opportunistic. If queuing runs out of memory, leave this frame with a
        // placeholder and let a later frame retry instead of unwinding through the GUI loop.
        return nullptr;
    }
}

bool ImageCache::isPendingCandidates(const std::vector<std::string> &candidates, int width,
                                     int height) const {
    if (candidates.empty() || width <= 0 || height <= 0) return false;
    std::string key = candidateKeyPrefix(candidates);
    if (isBmp(candidates.front())) key += "@native";
    else key += "@" + std::to_string(width) + "x" + std::to_string(height);

    // A set that already came up empty is retried on a timer in the background. That retry is not "loading" to
    // the viewer: reporting it would flip a game without artwork between "No picture" and "Loading picture".
    const auto known = entries_.find(key);
    if (known != entries_.end() && known->second.failed) return false;

    std::lock_guard<std::mutex> lock(workMutex_);
    return pending_.find(key) != pending_.end();
}

void ImageCache::invalidateCandidates(const std::vector<std::string> &candidates) {
    if (candidates.empty()) return;
    // New artwork may have appeared under any of these names. Not every one is there: a cover is in the game folder or on the SD card.
    for (const std::string &candidate : candidates)
        if (access(candidate.c_str(), F_OK) == 0) ArtworkIndex::instance().noteFile(candidate);
    const std::string prefix = candidateKeyPrefix(candidates);
    auto matches = [&](const std::string &key) {
        if (key.compare(0, prefix.size(), prefix) == 0) return true;
        for (const std::string &candidate : candidates) {
            if (!candidate.empty() && key.compare(0, candidate.size() + 1, candidate + "@") == 0)
                return true;
        }
        return false;
    };

    for (auto it = entries_.begin(); it != entries_.end();) {
        if (!matches(it->first)) { ++it; continue; }
        cachedBytes_ -= it->second.bytes;
        it = entries_.erase(it);
    }

    {
        std::lock_guard<std::mutex> lock(workMutex_);
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (matches(*it)) it = pending_.erase(it);
            else ++it;
        }
        for (auto it = workQueue_.begin(); it != workQueue_.end();) {
            if (!matches(it->key)) { ++it; continue; }
            it = workQueue_.erase(it);
        }
        completed_.erase(std::remove_if(completed_.begin(), completed_.end(),
                                        [&](const Completed &item) {
                                            return matches(item.key);
                                        }),
                         completed_.end());
    }
    ++generation_;
}

void ImageCache::workerLoop() {
    for (;;) {
        while (sem_wait(&workReady_) != 0) {
            if (errno == EINTR) continue;
            workerFailed_.store(true);
            return;
        }

        Work work;
        {
            std::lock_guard<std::mutex> lock(workMutex_);
            if (stopping_) return;
            if (workQueue_.empty()) continue;
            // Drop what is obsolete: requests last asked for kStaleTicks or more before the newest one.
            uint64_t newest = 0;
            for (const Work &queued : workQueue_) newest = std::max(newest, queued.tick);
            for (auto it = workQueue_.begin(); it != workQueue_.end();) {
                if (it->tick + kStaleTicks <= newest) {
                    pending_.erase(it->key);
                    it = workQueue_.erase(it);
                } else {
                    ++it;
                }
            }
            if (workQueue_.empty()) continue;
            work = std::move(workQueue_.front());
            workQueue_.pop_front();
        }

        auto loadAndFit = [&](const std::string &candidate) -> ImagePtr {
            if (candidate.empty()) return nullptr;
            // The directory index already knows which files exist; asking the file system for
            // a missing name in a huge folder costs tens of milliseconds.
            const ArtworkIndex::Presence known = ArtworkIndex::instance().lookup(candidate);
            if (known == ArtworkIndex::Presence::Absent) return nullptr;
            if (known == ArtworkIndex::Presence::Unknown && access(candidate.c_str(), F_OK) != 0)
                return nullptr;
            ImagePtr source = Image::load(candidate);
            if (!source || !source->valid()) {
                // Match the synchronous cache's recovery for drives that briefly fail an early read.
                usleep(5000);
                source = Image::load(candidate);
            }
            if (!source || !source->valid()) return nullptr;
            if (isBmp(candidate)) {
                // Prepared BMP variants must fit their view bounds. Reject a wrong or hostile
                // file here instead of retaining an unexpectedly large bitmap in the cache.
                if (source->width() > work.width || source->height() > work.height)
                    return nullptr;
                return source;
            }

            int targetW = work.width;
            int targetH = work.height;
            if (long(source->width()) * work.height > long(source->height()) * work.width)
                targetH = std::max(1, int(long(source->height()) * work.width / source->width()));
            else
                targetW = std::max(1, int(long(source->width()) * work.height / source->height()));
            return source->scaledTo(targetW, targetH);
        };

        ImagePtr image;
        try {
            for (size_t i = 0; i < work.candidates.size() && !image; ++i) {
                image = loadAndFit(work.candidates[i]);
            }
        } catch (...) {
            // Allocation and decoder exceptions must not escape a std::thread entry point:
            // an uncaught exception there calls std::terminate and exits the whole GUI.
            image.reset();
        }
        const bool loadedArtwork = bool(image);

        {
            std::lock_guard<std::mutex> lock(workMutex_);
            try {
                completed_.push_back({work.key, std::move(image)});
            } catch (...) {
                // If even publishing the result runs out of memory, forget the request so a
                // later visible frame can try again. Never let allocation failure kill the app.
                pending_.erase(work.key);
            }
        }
        // Missing artwork only costs candidate-path checks. Do not throttle the entire
        // visible queue for each coverless game; keep the pacing after actual decode.
        if (loadedArtwork) usleep(kArtworkWorkerPauseUs);
    }
}
