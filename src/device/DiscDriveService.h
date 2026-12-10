#pragma once

#include <condition_variable>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

// Polls Linux optical drives outside the frame loop and reads the small amount of
// system-specific metadata needed to identify a PS1 or Saturn disc.
class DiscDriveService {
public:
    enum class MediaState { NoDrive, NoDisc, Checking, Readable, Unsupported, Unreadable };
    enum class System { Unknown, PlayStation, Saturn };

    struct Snapshot {
        MediaState state = MediaState::NoDrive;
        System system = System::Unknown;
        std::string device;
        std::string model;
        std::string title;
        // Offline index title for the identifier (may be another region's name);
        // used only as an extra artwork search name. Empty when the index has none.
        std::string indexTitle;
        std::string identifier;
        std::string region;
        std::string error;
        int discNumber = 0, discCount = 0;   // Saturn IP.BIN "CD-2/4"; 0 = unknown
        uint64_t mediaFingerprint = 0;
        uint64_t generation = 0;
    };

    DiscDriveService();
    ~DiscDriveService();

    DiscDriveService(const DiscDriveService &) = delete;
    DiscDriveService &operator=(const DiscDriveService &) = delete;

    void start();
    void requestProbe();
    // While paused the drive is left alone (no probe): a backup reads the whole disc and must not share the drive with the polling.
    // Resuming makes one fresh probe.
    void setPaused(bool paused);
    Snapshot snapshot() const;

    static const char *stateName(MediaState state);
    static const char *systemName(System system);
    static int runProbeRequest(int inputFd, int outputFd);
    static Snapshot probeOnce(const Snapshot &previous, bool forceMetadataRead = false);

private:
    void workerLoop();
    Snapshot probeWithTimeout(const Snapshot &previous, bool forceMetadataRead);

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    Snapshot snapshot_;
    bool stopping_ = false;
    bool probeActive_ = false;
    bool probeRequested_ = false;
    bool forceMetadataRead_ = false;
    bool paused_ = false;
    std::chrono::steady_clock::time_point probeStarted_{};
    int outstandingProbePid_ = -1;
    bool probeCrashLogged_ = false;
    std::thread worker_;
};
