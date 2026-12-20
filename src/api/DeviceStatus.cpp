#include "api/DeviceStatus.h"

#include <cstring>
#include <fstream>
#include <sstream>

#include <dirent.h>
#include <sys/stat.h>

namespace api {

DeviceStatus::DeviceStatus(const std::string &coreNameFile, const std::string &procDir, const std::string &playingFile)
    : coreNameFile_(coreNameFile), procDir_(procDir), playingFile_(playingFile) {}

bool DeviceStatus::guiRunning() const {
    DIR *dir = opendir(procDir_.c_str());
    if (!dir) return true;   // cannot tell: the menu is the safer answer than "away"
    bool found = false;
    while (dirent *e = readdir(dir)) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        std::ifstream comm(procDir_ + "/" + e->d_name + "/comm");
        std::string name;
        if (!std::getline(comm, name) || name != "mister-gui") continue;
        std::ifstream cmd(procDir_ + "/" + e->d_name + "/cmdline", std::ios::binary);
        std::ostringstream all;
        all << cmd.rdbuf();
        const std::string line = all.str();   // arguments are separated by NUL
        bool helper = false;
        for (size_t at = 0; at < line.size();) {
            const std::string arg(line.c_str() + at);
            if (arg == "--api-service" || arg == "--attract" || arg == "--disc-probe-once" || arg == "--core-setup") helper = true;
            at += arg.size() + 1;
        }
        if (!helper) { found = true; break; }
    }
    closedir(dir);
    return found;
}

StatusSnapshot DeviceStatus::read() {
    StatusSnapshot s;
    std::ifstream core(coreNameFile_);
    std::string name;
    if (core && std::getline(core, name) && !name.empty()) s.coreName = name;
    s.guiShowing = guiRunning();
    // The launcher's record says which game was started last. It belongs to the core that runs now only when that core was loaded right after it
    // (a game started from Main's own menu minutes later is not that game).
    struct stat recordTime, coreTime;
    if (s.coreName != "MENU" && stat(playingFile_.c_str(), &recordTime) == 0 && stat(coreNameFile_.c_str(), &coreTime) == 0) {
        const long gap = long(coreTime.st_mtime) - long(recordTime.st_mtime);
        if (gap >= -2 && gap <= 90) {
            std::ifstream record(playingFile_);
            std::string system, path, title;
            if (std::getline(record, system) && std::getline(record, path) && std::getline(record, title)) {
                s.gameSystem = system;
                s.gamePath = path;
                s.gameTitle = title;
            }
        }
    }
    s.kiosk = kiosk_.enabled();
    return s;
}

}  // namespace api
