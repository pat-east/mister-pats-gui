#pragma once

#include <string>

// The folders the user leaves out of the GUI (docs/CURATION.md, U22): a folder of a system's games folder, on whichever drive it is.
// Nothing on the card changes and the stored game list keeps these files; only what is shown, counted and fetched leaves them out.
namespace skipped {

inline std::string lower(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// The name of a system's games folder ("games/NES" -> "NES").
inline std::string systemFolder(const std::string &dir) { return dir.substr(dir.find_last_of('/') + 1); }

// What a file's path is searched for; FAT and exFAT do not know upper and lower case.
inline std::string needle(const std::string &dir, const std::string &folder) { return lower("/" + systemFolder(dir) + "/" + folder + "/"); }

inline bool matches(const std::string &path, const std::string &needle) { return lower("/" + path).find(needle) != std::string::npos; }

// The part of a path below the system's folder, empty when it is not below it.
inline std::string below(const std::string &path, const std::string &dir) {
    const std::string mark = lower("/" + systemFolder(dir) + "/");
    const size_t at = lower("/" + path).find(mark);
    return at == std::string::npos ? std::string() : ("/" + path).substr(at + mark.size());
}

}  // namespace skipped
