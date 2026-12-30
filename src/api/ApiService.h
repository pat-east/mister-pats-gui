#pragma once

// `mister-gui --api-service`: the API as a second process of the same binary (docs/API.md, "Architecture"). It outlives the GUI (the GUI exits when
// a game starts), so it is detached from the GUI's terminal and session by whoever starts it; the file api.txt is its switch: gone = stop.
//
// What it leaves for the GUI to read, in the state directory (default /tmp/mister-api):
//   state   one line: "running 8080" (with the port), "off", or "stopped: Port 8080 in use" (a few words: the Status row shows them)
//   lock    held while a service runs, so a second start ends at once; it holds the service's pid

#include "api/CurationStore.h"
#include <memory>
#include <string>
#include <vector>

#include "api/ApiConfig.h"
#include "api/ApiCore.h"
#include "api/KeyInput.h"

namespace api {

constexpr const char *kStateDir = "/tmp/mister-api";

// The service's own achievement lookup (DeviceAchievements.cpp; the development build has none).
std::shared_ptr<AchievementSource> makeAchievementSource();

struct ServiceOptions {
    std::string configFile = kConfigFile;
    std::string stateDir = kStateDir;
    std::shared_ptr<AchievementSource> achievements;
    std::string version;
    std::string openApi;
    std::vector<HelpTopic> help;
    std::vector<std::string> hostNames;
    std::shared_ptr<StatusSource> status;
    std::shared_ptr<LibrarySource> library;
    std::shared_ptr<PlayControl> play;
    std::shared_ptr<PlaylistStore> playlists;
    std::shared_ptr<CurationStore> curation;
    std::shared_ptr<MisterFactsSource> facts;
    std::shared_ptr<GuiLink> gui;
    std::shared_ptr<IconSource> icons;
    std::shared_ptr<InstallSource> install;
    std::shared_ptr<IniSource> ini;
    std::shared_ptr<KeyInput> keys;
    std::string uploadDir, biosCatalog, biosBackupDir, backupRoot, backupScript;   // biosCatalog is the catalog text
    std::function<std::string()> backupLists;   // ApiSettings::backupLists
    std::string discCacheDir;                   // ApiSettings::discCacheDir
    int pollMs = 500;                  // how often the loop looks at signals; the file is read every 4th time
};

// Blocks until api.txt is gone, SIGTERM/SIGINT, or the port cannot be used. 0: ended as asked (including "the API is off: nothing to serve").
// 1: it could not start or keep running; the reason is in the state file.
int runService(const ServiceOptions &options);
// For tests and signal handlers: ends runService.
void requestStop();

}  // namespace api
