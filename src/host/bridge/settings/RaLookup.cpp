#include "bridge/settings/RaLookup.h"

#include <ctime>

#include "bridge/settings/RaProfile.h"

namespace RaLookup {

Http defaultHttp() {
    return [](const std::string &url, size_t maxBytes, int timeoutSeconds, const std::atomic<bool> &cancel) {
        return RaHttp::request(url, {}, {}, maxBytes, timeoutSeconds, cancel);
    };
}

namespace {
bool answered(const RaHttpResult &http, std::string &message, std::string &detail) {
    if (http.status == 0) { message = "RetroAchievements could not be reached."; detail = http.error; return false; }
    if (http.status == 401 || http.status == 403) { message = "RetroAchievements did not accept the Web API key."; detail = "HTTP " + std::to_string(http.status); return false; }
    return true;
}
}  // namespace

bool gameList(const RaFiles::Paths &paths, int console, const std::string &key, const Http &http, const std::atomic<bool> &cancel,
              std::unordered_map<std::string, long long> &table, std::string &message, std::string &detail) {
    const std::string cachePath = paths.directory + "/gamelist-" + std::to_string(console) + ".json";
    std::string why, json;
    long long fetchedAt = 0;
    // The list of a console changes slowly: it is kept on the card for a week (one request and one write, then nothing).
    if (RaFiles::loadStamped(cachePath, fetchedAt, json) && time(nullptr) - fetchedAt < 7 * 24 * 3600 && RaProfile::parseGameList(json, table, why)) return true;
    table.clear();
    const RaHttpResult answer = http("https://retroachievements.org/API/API_GetGameList.php?y=" + key + "&i=" + std::to_string(console) + "&h=1&f=1",
                                     8 * 1024 * 1024, 90, cancel);
    if (!answered(answer, message, detail)) return false;
    if (answer.status != 200 || !RaProfile::parseGameList(answer.body, table, why)) {
        message = why.empty() ? "The list of games could not be used." : why;
        detail = "HTTP " + std::to_string(answer.status);
        return false;
    }
    std::string saveError;
    RaFiles::saveStamped(cachePath, time(nullptr), answer.body, saveError);
    return true;
}

bool fetchProgress(const RaFiles::Paths &paths, const std::string &user, const std::string &key, long long gameId, const Http &http,
                   const std::atomic<bool> &cancel, patsgui::RaGameProgress &out, std::string &message, std::string &detail) {
    const std::string url = "https://retroachievements.org/API/API_GetGameInfoAndUserProgress.php?y=" + key + "&u=" + user + "&g=" + std::to_string(gameId);
    const RaHttpResult answer = http(url, 2 * 1024 * 1024, 45, cancel);
    if (!answered(answer, message, detail)) return false;
    std::string why;
    if (answer.status != 200 || !RaProfile::parseGameProgress(answer.body, out, why)) {
        message = why.empty() ? "The achievements could not be used." : why;
        detail = "HTTP " + std::to_string(answer.status);
        return false;
    }
    // One small write per fetch (a few KB), kept per account; the folder is bounded.
    std::string saveError;
    RaFiles::saveStamped(RaFiles::gameCachePath(paths, user, gameId), time(nullptr), answer.body, saveError);
    RaFiles::pruneGameCache(paths, 120);
    return true;
}

}  // namespace RaLookup
