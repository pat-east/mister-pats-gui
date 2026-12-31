#pragma once

// Takes the fingerprints of the library's files in the background (docs/CURATION.md, 3.8): a move is only recognized when the
// fingerprint was taken before the file went. The GUI lets it work while nobody touches a button; it reads at a bounded rate.

#include <atomic>
#include <string>
#include <thread>

class HashJob {
public:
    ~HashJob();
    // Call often. `quiet`: may it read now. Starts a run when there may be something to do (at most every `kAgainSeconds`).
    void update(bool quiet, float deltaSeconds, const std::string &databaseFile);
    void wait();   // until the run ends by itself (tests)

    static constexpr float kAgainSeconds = 60.0f;
    long long bytesPerSecond = 5 * 1024 * 1024;

private:
    void run(const std::string &file);
    std::thread thread_;
    std::atomic<bool> running_{false}, quiet_{false}, stop_{false};
    float again_ = 0.0f;
};
