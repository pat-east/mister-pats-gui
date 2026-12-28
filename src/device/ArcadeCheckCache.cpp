#include "ArcadeCheckCache.h"

#include <fstream>
#include <sstream>
#include <vector>

#include "SafeFileWrite.h"

namespace {
// 3: zips named from games/ ("/hbmame/x.zip") and games without a zip pass (2: every zip of the list, parts found by CRC). A file of an older
// version holds verdicts of an older rule and is not read.
constexpr const char *kHeader = "arcade-check 3";
}

bool ArcadeCheckCache::plain(const std::string &s) {
    return s.find_first_of("\t\r\n") == std::string::npos;
}

bool ArcadeCheckCache::load(const std::string &path) {
    loaded_.clear();
    current_.clear();
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    if (!std::getline(in, line) || line != kHeader) return false;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        size_t start = 0;
        for (;;) {
            const size_t tab = line.find('\t', start);
            if (tab == std::string::npos) { f.push_back(line.substr(start)); break; }
            f.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (f.size() != 6) continue;
        Record r;
        r.fingerprint = f[1];
        r.coreFound = f[2] == "1";
        r.coreFile = f[3];
        r.romFound = f[4] == "1";
        r.romCrcOk = f[5] == "1";
        loaded_[f[0]] = std::move(r);
    }
    return true;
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

bool ArcadeCheckCache::save(const std::string &path) const {
    std::ostringstream out;
    out << kHeader << '\n';
    for (const auto &kv : current_) {
        const Record &r = kv.second;
        out << kv.first << '\t' << r.fingerprint << '\t' << (r.coreFound ? 1 : 0) << '\t' << r.coreFile << '\t'
            << (r.romFound ? 1 : 0) << '\t' << (r.romCrcOk ? 1 : 0) << '\n';
    }
    return SafeFileWrite::atomicWrite(path, out.str());
}
