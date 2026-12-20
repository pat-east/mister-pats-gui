#pragma once

// The device's PlayControl (ApiCore.h): a launch is a request file for the menu GUI (LaunchInbox.h), leaving a game is `load_core` on Main's command
// pipe, the same line the GUI writes when it goes back to the menu.

#include <string>

#include "api/ApiCore.h"

namespace api {

constexpr const char *kMenuCore = "/media/fat/menu.rbf";
constexpr const char *kCommandPipe = "/dev/MiSTer_cmd";

class DevicePlay : public PlayControl {
public:
    DevicePlay(std::string inboxDir, std::string commandPipe = kCommandPipe, int waitMilliseconds = 3000);
    PlayOutcome launch(const LaunchRequest &request, bool guiShowing, bool gameRunning) override;
    bool returnToMenu(std::string &error) override;

private:
    std::string inbox_, pipe_;
    int wait_;
};

}  // namespace api
