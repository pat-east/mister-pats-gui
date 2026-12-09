#pragma once

// The naming and ordering rules of the saved Arcade lists, shared by the scan that writes them (LibraryScan) and by the in-place
// amendment that follows an Extra Core (GameDatabase::amendArcade), so both produce the same files.

#include <set>
#include <string>
#include <strings.h>

namespace arcadegroups {

// A file name for a group: the substitution LibretroIndex::open() already uses for its own cache file, extended to anything else a
// filesystem might object to. Keys that would land on the same name, including names differing only in case, which FAT does not
// tell apart, get a number, so two manufacturers never end up sharing one list. `used` holds the lower-case keys taken so far.
inline std::string groupKey(const char *prefix, const std::string &name, std::set<std::string> &used) {
    std::string safe;
    for (char c : name) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                           c == '.' || c == '(' || c == ')' || c == '&' || c == ',' || c == '\'';
        safe.push_back(plain ? c : '_');
    }
    if (safe.size() > 60) safe.resize(60);

    const std::string base = std::string(prefix) + safe;
    std::string key = base;
    for (int n = 2;; ++n) {
        std::string lower = key;
        for (char &c : lower)
            if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (used.insert(lower).second) return key;
        key = base + "-" + std::to_string(n);
    }
}

// The order of a game list: by file name, without regard to case.
inline bool nameLess(const std::string &a, const std::string &b) {
    const size_t sa = a.find_last_of('/'), sb = b.find_last_of('/');
    return strcasecmp(a.c_str() + (sa == std::string::npos ? 0 : sa + 1), b.c_str() + (sb == std::string::npos ? 0 : sb + 1)) < 0;
}

// MRA authors spell the same thing differently ("Beat 'Em Up" and "Beat 'em Up") and two tiles for one category is worse than
// either spelling, so names are grouped without regard to case or stray spaces.
inline std::string bucketKey(const std::string &name) {
    std::string out;
    bool space = false;
    for (char c : name) {
        if (c == ' ' || c == '\t') { space = !out.empty(); continue; }
        if (space) out.push_back(' ');
        space = false;
        out.push_back(c >= 'A' && c <= 'Z' ? char(c + 32) : c);
    }
    return out;
}

}  // namespace arcadegroups
