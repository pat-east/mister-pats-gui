#pragma once

// An InstallSource over plain directories: each storage is a folder, each system a folder below it. For the tests and the development build of the
// service (host/Main.cpp); the device uses DeviceInstall.

#include <map>
#include <sys/statvfs.h>

#include "api/GameFiles.h"
#include "api/InstallSource.h"

namespace api {

class DirInstall : public InstallSource {
public:
    struct System { std::string folder; std::vector<std::string> extensions; bool disc = false; };
    std::vector<StorageInfo> stores;
    std::map<std::string, System> systems;   // by name
    std::vector<std::string> added, removed, moved;
    bool failAdd = false;

    void addStorage(const std::string &id, const std::string &name, const std::string &kind, const std::string &root, bool writable = true) {
        StorageInfo s;
        s.id = id; s.name = name; s.kind = kind; s.root = root; s.writable = writable;
        stores.push_back(s);
    }

    std::vector<StorageInfo> storages() override {
        std::vector<StorageInfo> out = stores;
        for (StorageInfo &s : out) {
            struct statvfs v;
            if (statvfs(s.root.c_str(), &v) == 0) { s.freeBytes = (long long)v.f_bavail * (long long)v.f_frsize; s.totalBytes = (long long)v.f_blocks * (long long)v.f_frsize; }
        }
        return out;
    }
    std::vector<std::string> systemNames() override {
        std::vector<std::string> out;
        for (const auto &s : systems) out.push_back(s.first);
        return out;
    }
    std::string gameFolder(const std::string &systemName, const StorageInfo &storage) override {
        const auto it = systems.find(systemName);
        if (it == systems.end()) return std::string();
        const std::string path = storage.root + "/" + it->second.folder;
        return isDirectory(path) ? path : std::string();
    }
    std::vector<std::string> extensions(const std::string &systemName) override {
        const auto it = systems.find(systemName);
        return it == systems.end() ? std::vector<std::string>() : it->second.extensions;
    }
    bool discBased(const std::string &systemName) override {
        const auto it = systems.find(systemName);
        return it != systems.end() && it->second.disc;
    }
    bool gameAdded(const std::string &, const std::string &path) override { if (failAdd) return false; added.push_back(path); return true; }
    bool gameRemoved(const std::string &, const std::string &path) override { removed.push_back(path); return true; }
    void gameMoved(const std::string &, const std::string &oldPath, const std::string &newPath, const std::string &) override { moved.push_back(oldPath + " -> " + newPath); }
    std::string titleOf(const std::string &, const std::string &path) override { return withoutExtension(baseName(path)); }
};

}  // namespace api
