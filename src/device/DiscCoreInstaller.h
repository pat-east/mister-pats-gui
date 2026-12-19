#pragma once

#include <atomic>
#include <cstdint>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

class DiscCoreInstaller {
public:
    enum class State { Idle, Downloading, Verifying, Installing, Ready, Failed, Cancelled };
    struct Snapshot {
        State state = State::Idle;
        std::string message;
        uint64_t bytes = 0;
    };

    DiscCoreInstaller();
    ~DiscCoreInstaller();
    DiscCoreInstaller(const DiscCoreInstaller &) = delete;
    DiscCoreInstaller &operator=(const DiscCoreInstaller &) = delete;

    bool start();
    void cancel();
    Snapshot snapshot() const;
    bool busy() const;
    bool recoveryBlocked() const;
    // Newest release found on GitHub ("0.8.0"), empty until the lookup has worked.
    std::string latestVersion() const;
    void lookupLatest();

private:
    void workerLoop();
    bool installPackage(std::string &error);

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    Snapshot snapshot_;
    std::atomic<bool> cancel_{false};
    bool pending_ = false;
    bool stopping_ = false;
    bool recoveryBlocked_ = false;
    bool lookupPending_ = false;
    std::string latestVersion_;
    std::thread worker_;
};
