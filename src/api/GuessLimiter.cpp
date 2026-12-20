#include "api/GuessLimiter.h"

#include <algorithm>

namespace api {

namespace {
void dropOld(std::deque<double> &times, double now) {
    while (!times.empty() && now - times.front() > GuessLimiter::kWindow) times.pop_front();
}
}  // namespace

void GuessLimiter::prune(double now) {
    dropOld(global_, now);
    for (auto it = addresses_.begin(); it != addresses_.end();) {
        dropOld(it->second.times, now);
        if (it->second.times.empty() && it->second.lockedUntil <= now) it = addresses_.erase(it);
        else ++it;
    }
    while (addresses_.size() > kMaxAddresses) {   // a flood of addresses: forget the least recently seen
        auto oldest = addresses_.begin();
        for (auto it = addresses_.begin(); it != addresses_.end(); ++it)
            if (it->second.lastSeen < oldest->second.lastSeen) oldest = it;
        addresses_.erase(oldest);
    }
}

GuessLimiter::Verdict GuessLimiter::check(const std::string &address, double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    Verdict v;
    const auto it = addresses_.find(address);
    if (it != addresses_.end() && it->second.lockedUntil > now) {
        v.locked = true;
        v.retryAfter = int(it->second.lockedUntil - now + 0.999);
    }
    return v;
}

GuessLimiter::Verdict GuessLimiter::wrong(const std::string &address, double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    prune(now);
    Verdict v;
    Entry &e = addresses_[address];
    e.lastSeen = now;
    e.times.push_back(now);
    global_.push_back(now);
    if (int(e.times.size()) >= kPerAddress) {
        e.lockedUntil = now + kLockout;
        e.times.clear();
        v.locked = true;
        v.retryAfter = int(kLockout);
    }
    if (int(global_.size()) >= kGlobal) v.delayMs = kDelayMs;
    return v;
}

}  // namespace api
