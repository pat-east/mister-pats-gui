// Finds out why RetroAchievements answers a Web API request with 401. The key is read from the terminal without echo; it is never printed or
// written. Each variant of the request is sent once and only its status and the first part of the answer are shown (the key is cut out).
//
//   c++ -std=gnu++14 -Isrc/device -Isrc/host -Isrc/host/bridge tools/dev/ra-key-probe.cpp src/host/bridge/settings/RaHttp.cpp \
//       src/device/Downloader.cpp src/device/DebugLog.cpp src/device/MiniJson.cpp -o /tmp/ra-key-probe
//   /tmp/ra-key-probe <user name>

#include <cstdio>
#include <string>
#include <unistd.h>

#include "bridge/settings/RaHttp.h"

static std::string cut(std::string text, const std::string &key) {
    for (size_t at; !key.empty() && (at = text.find(key)) != std::string::npos;) text.replace(at, key.size(), "<key>");
    if (text.size() > 300) text = text.substr(0, 300) + "...";
    return text;
}

int main(int argc, char **argv) {
    if (argc != 2) { std::fprintf(stderr, "usage: ra-key-probe <user name>\n"); return 2; }
    const std::string user = argv[1];
    std::string key = getpass("RetroAchievements Web API key: ");
    std::printf("key length: %zu, only letters and digits: %s\n", key.size(),
                key.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") == std::string::npos ? "yes" : "NO");
    std::atomic<bool> cancel{false};
    struct V { const char *name; std::string url; };
    const std::string base = "https://retroachievements.org/API/";
    const V variants[] = {
        {"A  y + u (what the GUI sends)", base + "API_GetUserSummary.php?y=" + key + "&u=" + user + "&g=3&a=3"},
        {"B  z + y + u (older style)", base + "API_GetUserSummary.php?z=" + user + "&y=" + key + "&u=" + user + "&g=3&a=3"},
        {"C  a call that needs only y: Achievement of the Week", base + "API_GetAchievementOfTheWeek.php?y=" + key},
        {"D  user profile, y + u", base + "API_GetUserProfile.php?y=" + key + "&u=" + user},
    };
    for (const V &v : variants) {
        const RaHttpResult r = RaHttp::request(v.url, {}, {}, 1024 * 1024, 30, cancel);
        std::printf("\n%s\n  HTTP %d  %s\n  %s\n", v.name, r.status, r.error.c_str(), cut(r.body, key).c_str());
    }
    key.assign(key.size(), '\0');
    return 0;
}
