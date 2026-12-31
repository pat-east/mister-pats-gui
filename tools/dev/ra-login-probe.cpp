// Host-side check of the RetroAchievements sign-in with the same code the GUI uses (RaHttp), without the GUI and without writing any
// file. The password is read from the terminal without echo; it is not printed, not logged, not written. Prints only whether the
// sign-in was accepted, the user name and the points (never the token).
//
//   c++ -std=gnu++14 -Isrc/device -Isrc/host -Isrc/host/bridge tools/dev/ra-login-probe.cpp src/host/bridge/settings/RaHttp.cpp \
//       src/device/Downloader.cpp src/device/DebugLog.cpp src/device/MiniJson.cpp -o /tmp/ra-login-probe
//   /tmp/ra-login-probe <user name>

#include <cstdio>
#include <string>
#include <unistd.h>

#include "MiniJson.h"
#include "bridge/settings/RaHttp.h"

int main(int argc, char **argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: ra-login-probe <user name>\n"); return 2; }
    std::string password = getpass("RetroAchievements password: ");
    std::atomic<bool> cancel{false};
    const RaHttpResult r = RaHttp::request("https://retroachievements.org/dorequest.php",
                                           {{"r", "login2"}, {"u", argv[1]}, {"p", password}}, {}, 65536, 30, cancel);
    password.assign(password.size(), '\0');
    if (r.status == 0) { std::printf("no answer: %s\n", r.error.c_str()); return 1; }
    JsonValue json;
    std::string error;
    if (!parseJson(r.body, json, error)) { std::printf("HTTP %d, answer not readable\n", r.status); return 1; }
    if (json["Success"].boolean) {
        std::printf("accepted: user %s, %lld points (%lld softcore)\n", json["User"].asString().c_str(),
                    json["Score"].asInteger(-1), json["SoftcoreScore"].asInteger(-1));
        return 0;
    }
    std::printf("not accepted: HTTP %d, %s\n", r.status, json["Error"].asString().c_str());
    return 1;
}
