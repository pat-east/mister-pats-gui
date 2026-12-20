#pragma once

// The hand-over of "start this game" from the API service to the menu GUI (docs/API.md, "The central constraint"). The GUI owns everything that
// belongs to starting a game (the RetroAchievements core, MSU-1 cheats, Recently played, giving the screen back), so the service does not start
// games itself: it writes a request file, the running GUI takes it, starts the game as if the user had chosen it and writes the result.
// When the GUI is not on screen, the request waits (up to two minutes) for the GUI to come back.
// Both sides use plain files in one directory (on the device /tmp/mister-api), written to a temporary name and renamed.

#include <string>

namespace api {

constexpr const char *kInboxDir = "/tmp/mister-api";   // the service's state directory (ApiService.h)

struct LaunchRequest {
    std::string id;        // a number the service makes up; the answer carries it back
    std::string system;    // the system's name, as the library knows it
    std::string game;      // the game's path (the first version's file): how the GUI finds it
    std::string version;   // the file to start; empty: the game has one
    std::string title;
    long time = 0;         // seconds since 1970
};

struct LaunchResult {
    enum Kind { Started, NeedsVersion, Failed } kind = Failed;
    std::string error;
};

bool writeLaunchRequest(const std::string &dir, const LaunchRequest &request);
// Reads and removes the request; false when there is none or it is older than maxAgeSeconds.
bool takeLaunchRequest(const std::string &dir, LaunchRequest &out, long maxAgeSeconds = 120);
bool hasLaunchRequest(const std::string &dir);
void writeLaunchResult(const std::string &dir, const std::string &id, const LaunchResult &result);
bool readLaunchResult(const std::string &dir, const std::string &id, LaunchResult &out);   // false until the answer for this id is there
void clearLaunchFiles(const std::string &dir);

}  // namespace api
