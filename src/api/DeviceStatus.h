#pragma once

// The StatusSource of the real device: the core name Main publishes in /tmp/CORENAME, and whether the menu GUI is running (a `mister-gui` process
// that is neither this service nor the attract helper). The jobs come with the features that run them; until then they read "idle".

#include <string>

#include "api/ApiCore.h"
#include "KioskLock.h"

namespace api {

class DeviceStatus : public StatusSource {
public:
    explicit DeviceStatus(const std::string &coreNameFile = "/tmp/CORENAME", const std::string &procDir = "/proc", const std::string &playingFile = "/tmp/mister-pat-playing");
    StatusSnapshot read() override;

private:
    bool guiRunning() const;
    std::string coreNameFile_, procDir_, playingFile_;
    KioskLock kiosk_;
};

}  // namespace api
