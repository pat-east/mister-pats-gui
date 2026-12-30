#include "ArcadeCheckCache.h"

#include <vector>

#include "db/Cache.h"

namespace {
constexpr const char *kCacheName = "arcade-check";
// 3: zips named from games/ ("/hbmame/x.zip") and games without a zip pass (2: every zip of the list, parts found by CRC). A record of an
// older rule is not read.
constexpr const char *kRule = "3";
}

bool ArcadeCheckCache::plain(const std::string &s) {
    return s.find_first_of("\t\r\n") == std::string::npos;
}

void ArcadeCheckCache::load() {
    loaded_.clear();
    current_.clear();
    for (const db::cache::Item &item : db::cache::all(kCacheName)) {
        if (item.stamp != kRule) continue;
        std::vector<std::string> f;
        size_t start = 0;
        for (;;) {
            const size_t tab = item.value.find('\t', start);
            if (tab == std::string::npos) { f.push_back(item.value.substr(start)); break; }
            f.push_back(item.value.substr(start, tab - start));
            start = tab + 1;
        }
        if (f.size() != 5) continue;
        Record r;
        r.fingerprint = f[0];
        r.coreFound = f[1] == "1";
        r.coreFile = f[2];
        r.romFound = f[3] == "1";
        r.romCrcOk = f[4] == "1";
        loaded_[item.key] = std::move(r);
    }
}

bool ArcadeCheckCache::lookup(ArcadeEntry &entry, const std::string &fingerprint) {
    const auto it = loaded_.find(entry.mraPath);
    if (it == loaded_.end() || it->second.fingerprint != fingerprint) return false;
    entry.coreFound = it->second.coreFound;
    entry.coreFile = it->second.coreFile;
    entry.romFound = it->second.romFound;
    entry.romCrcOk = it->second.romCrcOk;
    current_[entry.mraPath] = it->second;
    return true;
}

void ArcadeCheckCache::store(const ArcadeEntry &entry, const std::string &fingerprint) {
    if (!plain(entry.mraPath) || !plain(fingerprint) || !plain(entry.coreFile)) return;
    Record r;
    r.fingerprint = fingerprint;
    r.coreFound = entry.coreFound;
    r.coreFile = entry.coreFile;
    r.romFound = entry.romFound;
    r.romCrcOk = entry.romCrcOk;
    current_[entry.mraPath] = std::move(r);
}

bool ArcadeCheckCache::save() const {
    std::vector<db::cache::Item> items;
    for (const auto &kv : current_) {
        const Record &r = kv.second;
        items.push_back({kv.first, kRule, r.fingerprint + '\t' + (r.coreFound ? '1' : '0') + '\t' + r.coreFile + '\t' +
                                          (r.romFound ? '1' : '0') + '\t' + (r.romCrcOk ? '1' : '0')});
    }
    return db::cache::replace(kCacheName, items);
}

bool ArcadeCheckCache::clear() { return db::cache::clear(kCacheName); }
