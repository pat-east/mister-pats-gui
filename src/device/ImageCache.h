#pragma once

#include <cstdint>
#include <atomic>
#include <deque>
#include <mutex>
#include <semaphore.h>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Image.h"

// Keeps scaled artwork around within both an entry and byte limit, while decoding misses off
// the render path so scrolling stays responsive on a library with thousands of entries.
class ImageCache {
public:
    // Decoded pictures kept in RAM, least recently used out first. A cover is about 100 to 150 KB; the system icons
    // and the covers of the different views (each size is its own entry) share this budget.
    explicit ImageCache(size_t maxEntries = 400,
                        size_t maxBytes = 48u * 1024u * 1024u);
    ~ImageCache();

    ImageCache(const ImageCache &) = delete;
    ImageCache &operator=(const ImageCache &) = delete;

    // Call once per frame. The budget limits the time spent *decoding* in this frame —
    // not the time since the frame began, which everything else would use up first.
    // One boxart costs roughly 47 ms here, so in practice this allows one per frame.
    void beginFrame(int budgetMs = 8);

    // Returns the picture scaled to fit inside the given box, keeping its proportions.
    // Set resize=false when the source is already authored at its display size; width and
    // height still validate the request, but the decoded pixels are cached unchanged.
    // Returns nullptr while a decode is still pending or if the file cannot be read.
    ImagePtr get(const std::string &path, int width, int height, bool resize = true);

    // Tries a second location when the first holds nothing. A miss is cached for a while, so
    // scrolling past the same missing artwork repeatedly costs one failed open rather than
    // one per frame — but it is retried after that, rather than blacklisted forever. A drive
    // that is still settling right after boot can turn a real picture into a miss for the
    // first attempt or two, and that must not become permanent.
    ImagePtr get(const std::string &path, const std::string &fallback, int width, int height);

    // Queues a cover decode/resize on the image worker. Completed images are adopted by the
    // render thread at beginFrame(), so entries_ and generation_ remain single-threaded.
    ImagePtr requestAsync(const std::string &path, const std::string &fallback, int width,
                          int height, bool priority = false);

    // Tries candidate paths in order on the image worker. This lets callers preserve format
    // and location fallbacks without probing the filesystem on the render thread.
    ImagePtr requestAsyncCandidates(const std::vector<std::string> &candidates, int width,
                                    int height, bool priority = false);
    bool isPendingCandidates(const std::vector<std::string> &candidates, int width,
                             int height) const;

    // Drops cached results for one candidate set so newly written artwork can be requested
    // immediately instead of waiting for a cached miss to expire.
    void invalidateCandidates(const std::vector<std::string> &candidates);

    // Drops every decoded picture: after files were written over in bulk (box art reloaded for the region).
    void clear() { entries_.clear(); cachedBytes_ = 0; ++generation_; }

    size_t size() const { return entries_.size(); }
    size_t memoryBytes() const { return cachedBytes_; }

    // Counts successful decodes and first failed lookups. Incremental screens watch this
    // so a resting tile shows newly arrived artwork or replaces a loading placeholder
    // with its missing-picture state.
    uint64_t generation() const { return generation_; }

private:
    struct Entry {
        ImagePtr image;
        bool failed = false;
        uint64_t lastUsed = 0;
        uint64_t failedAtTick = 0;
        size_t bytes = 0;
    };

    void evictIfNeeded();
    bool storeEntry(const std::string &key, Entry entry);
    void workerLoop();

    struct Work {
        std::string key;
        std::vector<std::string> candidates;
        int width;
        int height;
        uint64_t tick = 0;   // the frame in which the picture was last asked for (a visible tile asks again on every redraw)
    };
    struct Completed {
        std::string key;
        ImagePtr image;
    };

    std::unordered_map<std::string, Entry> entries_;
    size_t maxEntries_;
    size_t maxBytes_;
    size_t cachedBytes_ = 0;
    uint64_t tick_ = 0;
    uint64_t generation_ = 0;
    int budgetMs_ = 0;
    int64_t decodedMs_ = 0;

    mutable std::mutex workMutex_;
    sem_t workReady_{};
    bool semaphoreReady_ = false;
    std::deque<Work> workQueue_;
    std::vector<Completed> completed_;
    std::unordered_set<std::string> pending_;
    bool stopping_ = false;
    bool workerStarted_ = false;
    bool workerUnavailable_ = false;
    std::atomic<bool> workerFailed_{false};
    std::thread worker_;
};
