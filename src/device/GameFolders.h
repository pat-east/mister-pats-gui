#pragma once

// Where the games are (Settings -> Library -> Game folders): the SD card and the USB drives, each of which can be switched off, and folders the
// user added (a mounted network share). A folder holds system folders as a drive does: <folder>/<System> or <folder>/games/<System>.
//
// Header only, so every program and test that reads the game list has it without a new source file. The choice is stored with the GUI's other
// settings (Preferences), which hands it over here when it is read or saved.

#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <mutex>
#include <string>
#include <vector>

#include "Paths.h"

namespace gamefolders {

struct Config {
    bool merge = false;                // a system found in several folders: read all of them (off: only the one with the most games)
    std::vector<std::string> off;      // drives ("/media/fat", "/media/usb0") and added folders whose games are not read
    std::vector<std::string> custom;   // folders the user added
};

namespace detail {
inline std::mutex &mutex() { static std::mutex m; return m; }
inline Config &config() { static Config c; return c; }
inline std::string &mirrorRoot() { static std::string r = MISTER_PAT_ROOT "/media"; return r; }
inline std::atomic<bool> &coversOnCard() { static std::atomic<bool> on{false}; return on; }
inline std::atomic<bool> &cardHasCovers() { static std::atomic<bool> has{false}; return has; }
}  // namespace detail

inline Config current() {
    std::lock_guard<std::mutex> lock(detail::mutex());
    return detail::config();
}
inline void set(const Config &config) {
    std::lock_guard<std::mutex> lock(detail::mutex());
    detail::config() = config;
}

inline bool contains(const std::vector<std::string> &list, const std::string &value) { return std::find(list.begin(), list.end(), value) != list.end(); }
inline bool below(const std::string &path, const std::string &folder) {
    return path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 && path[folder.size()] == '/';
}
inline bool isDrive(const std::string &path) {
    return path == "/media/fat" || (path.size() == 11 && path.compare(0, 10, "/media/usb") == 0 && path[10] >= '0' && path[10] <= '7');
}
inline bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
// A share that is not mounted leaves its empty directory behind.
inline bool reachable(const std::string &path) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;
    bool any = false;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name != "." && name != "..") { any = true; break; }
    }
    closedir(d);
    return any;
}

// The roots to look for game folders in: the connected drives that are not switched off, then the added folders.
inline std::vector<std::string> gameRoots(const std::vector<std::string> &drives, const Config &config) {
    std::vector<std::string> out;
    for (const std::string &drive : drives)
        if (!contains(config.off, drive)) out.push_back(drive);
    for (const std::string &folder : config.custom)
        if (!contains(config.off, folder) && !contains(out, folder)) out.push_back(folder);
    return out;
}

// The other folders of the same system in the chosen roots; empty unless folders are merged. `keyOf` names the system of a folder
// (SystemCatalog::keyFor: games/Genesis belongs to MegaDrive).
inline std::vector<std::string> otherSystemDirs(const std::string &primary, const std::vector<std::string> &drives,
                                                std::string (*keyOf)(const std::string &)) {
    const Config config = current();
    std::vector<std::string> out;
    const size_t slash = primary.find_last_of('/');
    if (!config.merge || slash == std::string::npos) return out;
    const std::string key = keyOf(primary.substr(slash + 1));
    for (const std::string &root : gameRoots(drives, config))
        for (const std::string &parent : {root + "/games", root}) {
            DIR *d = opendir(parent.c_str());
            if (!d) continue;
            while (dirent *entry = readdir(d)) {
                const std::string name = entry->d_name;
                const std::string dir = parent + "/" + name;
                if (name[0] != '.' && dir != primary && strcasecmp(keyOf(name).c_str(), key.c_str()) == 0 && isDirectory(dir)) out.push_back(dir);
            }
            closedir(d);
        }
    return out;
}

inline bool isInAddedFolder(const std::string &path) {
    for (const std::string &folder : current().custom)
        if (below(path, folder)) return true;
    return false;
}

// Pictures of games in an added folder are written to the SD card: the folder may be read-only, and a share is slow to write. By system and
// not by folder, so they stay when a share is mounted somewhere else.
inline std::string cardMediaDir(const std::string &systemKey) { return detail::mirrorRoot() + "/" + systemKey; }

// Settings -> Library -> "Save covers on the SD card" does the same for every game: nothing is written to the game folders, and removing
// mister-pat removes the pictures. Pictures that are in the other place, from before it was switched, are still shown.
inline bool coversOnCard() { return detail::coversOnCard(); }
// Whether there are pictures on the card already; looked up when the library is loaded, so no game asks for files in vain.
inline void lookForCardCovers() { detail::cardHasCovers() = isDirectory(detail::mirrorRoot()); }
inline void setCoversOnCard(bool on) {
    detail::coversOnCard() = on;
    lookForCardCovers();
}
inline bool savesToCard(const std::string &path) { return coversOnCard() || isInAddedFolder(path); }
inline bool cardInUse() { return coversOnCard() || detail::cardHasCovers() || !current().custom.empty(); }
// A picture's path on the card without its ending. A game on a network share can have a name the SD card (exFAT) does not take.
inline std::string cardMediaBase(const std::string &systemKey, const std::string &game) {
    std::string name = game;
    for (char &c : name)
        if (static_cast<unsigned char>(c) < 0x20 || std::string("\\/:*?\"<>|").find(c) != std::string::npos) c = '_';
    return cardMediaDir(systemKey) + "/" + name;
}

inline bool makeDirectories(const std::string &path) {
    for (size_t slash = path.find('/', 1);; slash = path.find('/', slash + 1)) {
        const std::string part = path.substr(0, slash);
        if (mkdir(part.c_str(), 0777) != 0 && errno != EEXIST) return false;
        if (slash == std::string::npos) return isDirectory(path);
    }
}

enum class AddResult { Ok, NotAbsolute, NotFound, AlreadyThere, Covered };

// Checks a typed folder and puts it in the list. `path` comes back without trailing slashes.
inline AddResult add(Config &config, std::string &path) {
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    if (path.size() < 2 || path[0] != '/' || path.find_first_of("|\t\r\n") != std::string::npos || path.find("/..") != std::string::npos)
        return AddResult::NotAbsolute;
    if (contains(config.custom, path)) return AddResult::AlreadyThere;
    if (isDrive(path)) return AddResult::Covered;
    for (const std::string &folder : config.custom)
        if (below(path, folder)) return AddResult::Covered;
    const std::string games = "/games";
    const bool isGames = path.size() > games.size() && path.compare(path.size() - games.size(), games.size(), games) == 0;
    if (isGames && isDrive(path.substr(0, path.size() - games.size()))) return AddResult::Covered;
    for (const char *drive : {"/media/fat", "/media/usb0", "/media/usb1", "/media/usb2", "/media/usb3", "/media/usb4", "/media/usb5", "/media/usb6", "/media/usb7"})
        if (below(path, std::string(drive) + games)) return AddResult::Covered;
    if (!isDirectory(path)) return AddResult::NotFound;
    config.custom.push_back(path);
    return AddResult::Ok;
}

inline std::string join(const std::vector<std::string> &list) {
    std::string out;
    for (const std::string &item : list) out += (out.empty() ? "" : "|") + item;
    return out;
}
inline std::vector<std::string> split(const std::string &text) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start < text.size()) {
        size_t bar = text.find('|', start);
        if (bar == std::string::npos) bar = text.size();
        if (bar > start) out.push_back(text.substr(start, bar - start));
        start = bar + 1;
    }
    return out;
}

}  // namespace gamefolders
