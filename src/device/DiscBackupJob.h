#pragma once

// Runs one disc backup (DiscBackup.h) on its own thread and lets the frame loop look at it: progress, speed, the outcome. One job at a time.
// Destroying the job cancels it and waits, so a backup never outlives the GUI half-written (its unfinished folder is removed by the backup).

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>

#include "DiscBackup.h"

class DiscBackupJob {
public:
    struct Status {
        bool running = false;
        bool finished = false;                  // the outcome below is valid, until reset()
        discbackup::Progress progress;
        discbackup::Outcome outcome;
        std::string name, system, volumeName;
        double elapsedSeconds = 0.0;
    };

    DiscBackupJob() = default;
    ~DiscBackupJob();
    DiscBackupJob(const DiscBackupJob &) = delete;
    DiscBackupJob &operator=(const DiscBackupJob &) = delete;

    // Starts copying the disc in `device` ("/dev/sr0"). False when a job is running or has not been reset yet.
    bool start(const std::string &device, const discbackup::Request &request);
    void cancel();
    // Forgets a finished job (joins its thread).
    void reset();

    Status status() const;
    bool active() const;   // running now

private:
    void run(std::string device, discbackup::Request request);

    mutable std::mutex mutex_;
    std::thread thread_;
    std::atomic<bool> cancel_{false};
    bool running_ = false, finished_ = false;
    discbackup::Progress progress_;
    discbackup::Outcome outcome_;
    discbackup::Request request_;
    std::chrono::steady_clock::time_point started_{}, ended_{};
};
