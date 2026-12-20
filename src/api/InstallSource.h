#pragma once

// What installing, renaming and deleting games need from the device, behind an interface so the tests work in a scratch folder (docs/API.md,
// "Installing, renaming and deleting games"). The real one is DeviceInstall (Library, GameDatabase, Favorites, History, Playlists of src/device/);
// DirInstall.h is a small one over a plain directory, for the tests and the development build of the service.

#include <memory>
#include <string>
#include <vector>

namespace api {

struct StorageInfo {
    std::string id;            // "sd", "usb0", "network": opaque to clients
    std::string name;          // "SD card", "USB 0"
    std::string kind;          // sd, usb, network
    std::string root;          // the mount point; never leaves the service
    bool writable = false;
    long long freeBytes = 0;
    long long totalBytes = 0;
};

class InstallSource {
public:
    virtual ~InstallSource() = default;
    virtual std::vector<StorageInfo> storages() = 0;
    // The names of the systems that have a game folder on some device (also those with no game in the library yet).
    virtual std::vector<std::string> systemNames() = 0;
    // The folder the system keeps its games in on this device, empty when it has none there (no folder is made for a system).
    virtual std::string gameFolder(const std::string &systemName, const StorageInfo &storage) = 0;
    // The file extensions the system's games use, lower case with the dot.
    virtual std::vector<std::string> extensions(const std::string &systemName) = 0;
    // Games of this system are folders of tracks (Saturn, PlayStation, Mega-CD ...).
    virtual bool discBased(const std::string &systemName) = 0;
    // A game is in place (a file, or the folder of a disc game): list it in the library. False when the list could not be written.
    virtual bool gameAdded(const std::string &systemName, const std::string &path) = 0;
    // A game is gone: take it out of the library list.
    virtual bool gameRemoved(const std::string &systemName, const std::string &path) = 0;
    // The game's file moved: favorites and playlists follow, the entry in Recently played is dropped.
    virtual void gameMoved(const std::string &systemName, const std::string &oldPath, const std::string &newPath, const std::string &newTitle) = 0;
    // The name the GUI shows for a system folder of the BIOS catalog ("TGFX16" is "TurboGrafx-16"); the folder key itself when unknown.
    virtual std::string systemNameFor(const std::string &folderKey) { return folderKey; }
    // The title the library shows for a path (the file name without the extension).
    virtual std::string titleOf(const std::string &systemName, const std::string &path) = 0;
};

// The device's (DeviceInstall.cpp); the development build of the service (host/Main.cpp) has one over a scratch folder.
std::shared_ptr<InstallSource> makeInstallSource();

}  // namespace api
