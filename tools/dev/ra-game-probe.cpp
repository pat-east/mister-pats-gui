// Lists the achievements of RetroAchievements games with the OFFICIAL client interface (the one the RA Main uses): sign in once with
// your own account, ask for the "patch" data of each game id, print the core achievements sorted by points, the cheapest first.
// The password is read from the terminal without echo and is never printed or written; neither is the session token.
//
//   c++ -std=gnu++14 -Isrc/device -Isrc/host -Isrc/host/bridge tools/dev/ra-game-probe.cpp src/host/bridge/settings/RaHttp.cpp \
//       src/device/Downloader.cpp src/device/DebugLog.cpp src/device/MiniJson.cpp -o /tmp/ra-game-probe
//   /tmp/ra-game-probe <user name> <game id> [<game id> ...]       e.g. 228 (Super Mario World) 648 (Street Fighter II Turbo)

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <vector>

#include "MiniJson.h"
#include "bridge/settings/RaHttp.h"

static const char *kUrl = "https://retroachievements.org/dorequest.php";

int main(int argc, char **argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: ra-game-probe <user name> <game id> [<game id> ...]\n"); return 2; }
    std::string password = getpass("RetroAchievements password: ");
    std::atomic<bool> cancel{false};
    RaHttpResult login = RaHttp::request(kUrl, {{"r", "login2"}, {"u", argv[1]}, {"p", password}}, {}, 65536, 30, cancel);
    password.assign(password.size(), '\0');
    JsonValue lj;
    std::string e;
    if (login.status == 0 || !parseJson(login.body, lj, e) || !lj["Success"].boolean) {
        std::printf("sign-in failed (HTTP %d)\n", login.status);
        return 1;
    }
    const std::string user = lj["User"].asString(), token = lj["Token"].asString();
    std::printf("signed in as %s\n", user.c_str());

    for (int i = 2; i < argc; ++i) {
        RaHttpResult r = RaHttp::request(kUrl, {{"r", "patch"}, {"u", user}, {"t", token}, {"g", argv[i]}}, {}, 4 * 1024 * 1024, 60, cancel);
        JsonValue j;
        if (r.status != 200 || !parseJson(r.body, j, e) || !j["Success"].boolean) { std::printf("\ngame %s: no data (HTTP %d)\n", argv[i], r.status); continue; }
        const JsonValue &data = j["PatchData"];
        struct A { std::string title, desc; long long points; };
        std::vector<A> list;
        const JsonValue &all = data["Achievements"];
        for (size_t k = 0; k < all.items.size(); ++k) {
            const JsonValue &a = all.items[k];
            if (a["Flags"].asInteger() != 3) continue;   // 3 = core set (5 = unofficial)
            list.push_back({a["Title"].asString(), a["Description"].asString(), a["Points"].asInteger()});
        }
        std::stable_sort(list.begin(), list.end(), [](const A &x, const A &y) { return x.points < y.points; });
        std::printf("\n=== %s (game %s): %zu core achievements ===\n", data["Title"].asString().c_str(), argv[i], list.size());
        for (size_t k = 0; k < list.size() && k < 25; ++k)
            std::printf("%3lld pt  %-34.34s  %s\n", list[k].points, list[k].title.c_str(), list[k].desc.c_str());
    }
    return 0;
}
