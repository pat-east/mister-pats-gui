#pragma once

// Limits for wrong tokens (docs/API.md, "Security"). The token is short because a person types it, so guessing has to be slow:
//   - 5 wrong tokens from one address within a minute lock that address out for 5 minutes (429); the correct token still works from other addresses.
//   - 30 wrong tokens from all addresses within a minute make every further wrong answer wait one second.
// The clock is a parameter (seconds), so the rules are tested without waiting.

#include <deque>
#include <map>
#include <mutex>
#include <string>

namespace api {

class GuessLimiter {
public:
    static constexpr int kPerAddress = 5;
    static constexpr int kGlobal = 30;
    static constexpr double kWindow = 60.0;
    static constexpr double kLockout = 300.0;
    static constexpr int kDelayMs = 1000;
    static constexpr size_t kMaxAddresses = 512;   // bounded memory: the oldest entries go first

    struct Verdict {
        bool locked = false;
        int retryAfter = 0;   // seconds, when locked
        int delayMs = 0;      // how long a wrong answer waits
    };

    // Before the token is looked at: is this address locked out?
    Verdict check(const std::string &address, double now);
    // After a wrong token: remembered; the verdict says whether this answer waits and whether the address is locked now.
    Verdict wrong(const std::string &address, double now);

private:
    struct Entry { std::deque<double> times; double lockedUntil = 0; double lastSeen = 0; };
    void prune(double now);
    std::mutex mutex_;
    std::map<std::string, Entry> addresses_;
    std::deque<double> global_;
};

}  // namespace api
