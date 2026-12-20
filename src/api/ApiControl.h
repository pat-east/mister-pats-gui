#pragma once

// The GUI's side of the API service (docs/API.md, "Settings -> System -> API"): switches it on and off, keeps its settings in api.txt, starts the
// service process and reads how it is doing. It knows no GUI; the Settings adapter calls it.
//
//   on        api.txt exists and is valid. Switching on makes a NEW token, starts the service and waits for "running" (or the reason it could not).
//   off       api.txt is deleted; the service notices within a few seconds, and is asked to end at once (SIGTERM).
//   flags     "Allow control", "Allow managing games" and MCP are written into api.txt; the running service reads the file again. Control and
//             managing start Off at every switch-on (a switch that was on last week is not silently on again); MCP starts On.
//   port      kept in api-port.txt, so it survives the API being off (the row Port is shown then too). 8080 until it is changed.

#include <functional>
#include <string>

#include "api/ApiConfig.h"
#include "api/ApiService.h"

namespace api {

struct ControlPaths {
    std::string configFile = kConfigFile;
    std::string portFile = MISTER_PAT_ROOT "/api-port.txt";
    std::string stateDir = kStateDir;
};

struct ControlInfo {
    bool on = false;
    enum class State { Off, Running, Stopped } state = State::Off;
    std::string stoppedReason;     // a few words, from the service's state file
    ApiConfig config;              // the token is empty when off
    int port = kDefaultPort;       // the port set (also while off)
    std::string address;           // "http://192.168.1.20:8080"; empty: no network
};

class ApiControl {
public:
    // `spawn` starts the service process detached from the caller (default: `mister-gui --api-service` through the program's own path).
    explicit ApiControl(const ControlPaths &paths = ControlPaths(), std::function<bool()> spawn = std::function<bool()>());

    ControlInfo info() const;
    // Switches on with a new token. false: it did not start; `error` says why in a sentence ("Port 8080 is in use by another program."), and
    // the API is off again (api.txt removed).
    bool enable(std::string &error);
    void disable();
    // The GUI starts: when api.txt says on and no service runs (after a reboot, or one that ended), start it. Does not wait.
    void ensureRunning();
    // On: rewritten in api.txt, taken over by the running service. Off: remembered for the next switch-on.
    bool setAllowControl(bool on);
    bool setAllowManageGames(bool on);
    bool setMcp(bool on);
    // 1024..65535. On: the service moves to the new port and the call waits for it; false with `error` (the old port stays) when that fails.
    bool setPort(int port, std::string &error);

    bool serviceRunning() const;

    static std::string localAddress();   // the first IPv4 address of eth0, else wlan0, else any but loopback; empty when none

private:
    bool waitForState(std::string &stateLine, int milliseconds) const;
    std::string readState() const;
    int storedPort() const;
    bool stopService(int milliseconds);
    bool update(const std::function<void(ApiConfig &)> &change);

    ControlPaths paths_;
    std::function<bool()> spawn_;
};

}  // namespace api
