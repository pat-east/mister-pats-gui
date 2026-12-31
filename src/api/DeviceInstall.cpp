#include <algorithm>
#include <cstdio>

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "api/GameFiles.h"
#include "api/InstallSource.h"
#include "GameDatabase.h"
#include "GameLibrary.h"
#include "SystemCatalog.h"

namespace api {
namespace {

bool isMountOf(const std::string &path, const std::string &parent) {
    struct stat a, b;
    return stat(path.c_str(), &a) == 0 && stat(parent.c_str(), &b) == 0 && S_ISDIR(a.st_mode) && a.st_dev != b.st_dev;
}

class DeviceInstall : public InstallSource {
public:
    std::vector<StorageInfo> storages() override {
        std::vector<StorageInfo> out;
        auto add = [&](const std::string &id, const std::string &name, const std::string &kind, const std::string &root) {
            StorageInfo s;
            s.id = id; s.name = name; s.kind = kind; s.root = root;
            s.writable = access(root.c_str(), W_OK) == 0;
            struct statvfs v;
            if (statvfs(root.c_str(), &v) == 0) {
                s.freeBytes = (long long)v.f_bavail * (long long)v.f_frsize;
                s.totalBytes = (long long)v.f_blocks * (long long)v.f_frsize;
            }
            out.push_back(s);
        };
        add("sd", "SD card", "sd", "/media/fat");
        for (int n = 0; n < 8; ++n) {
            const std::string root = "/media/usb" + std::to_string(n);
            if (isMountOf(root, "/media")) add("usb" + std::to_string(n), "USB " + std::to_string(n), "usb", root);
        }
        if (isMountOf("/media/fat/cifs", "/media/fat")) add("network", "Network", "network", "/media/fat/cifs");
        return out;
    }

    std::vector<std::string> systemNames() override {
        GameLibrary library;
        library.load();
        std::vector<std::string> out;
        for (const GameSystem &s : library.systems()) if (!s.romDirs.empty() && !s.isArcade) out.push_back(s.name);
        return out;
    }

    std::string gameFolder(const std::string &systemName, const StorageInfo &storage) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        if (!system) return std::string();
        const std::vector<StorageInfo> all = storages();
        for (const std::string &dir : system->romDirs) {
            // The longest root that holds the folder is its device (the network share sits below the SD card's mount).
            const StorageInfo *owner = nullptr;
            for (const StorageInfo &s : all) if (dir.compare(0, s.root.size() + 1, s.root + "/") == 0 && (!owner || s.root.size() > owner->root.size())) owner = &s;
            if (owner && owner->id == storage.id && isDirectory(dir)) return dir;
        }
        return std::string();
    }

    std::vector<std::string> extensions(const std::string &systemName) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        std::vector<std::string> out;
        if (system) for (const std::string &e : system->romExts) { std::string x = e; for (char &c : x) c = char(std::tolower(static_cast<unsigned char>(c))); out.push_back(x); }
        return out;
    }

    bool discBased(const std::string &systemName) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        return system && system->discBased;
    }

    bool gameAdded(const std::string &systemName, const std::string &path) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        if (!system || system->dbKey.empty()) return true;
        const std::unique_ptr<GameDatabase> list = GameDatabase::open();
        GameDatabase &db = *list;
        bool listed = false;
        if (!db.exists() || !db.load()) return true;   // no list yet: the first scan finds it
        return db.amendSystem(system->dbKey, path, &listed);
    }

    bool gameRemoved(const std::string &systemName, const std::string &path) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        if (!system || system->dbKey.empty()) return true;
        const std::unique_ptr<GameDatabase> list = GameDatabase::open();
        GameDatabase &db = *list;
        if (!db.exists() || !db.load()) return true;
        return db.removeSystemGame(system->dbKey, path);
    }

    void gameMoved(const std::string &, const std::string &, const std::string &, const std::string &) override {}   // the playlist store follows the move

    std::string systemNameFor(const std::string &key) override { return SystemCatalog::displayName(key); }

    std::string titleOf(const std::string &systemName, const std::string &path) override {
        GameLibrary library;
        library.load();
        const GameSystem *system = library.findSystem(systemName);
        return system ? GameLibrary::nameFor(*system, path) : withoutExtension(baseName(path));
    }
};

}  // namespace

std::shared_ptr<InstallSource> makeInstallSource() { return std::make_shared<DeviceInstall>(); }

}  // namespace api
