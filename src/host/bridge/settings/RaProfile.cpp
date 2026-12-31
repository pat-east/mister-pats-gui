#include "bridge/settings/RaProfile.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "MiniJson.h"

namespace RaProfile {

std::string niceDate(const std::string &iso) {
    static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int y = 0, m = 0, d = 0;
    if (iso.size() >= 10 && std::sscanf(iso.c_str(), "%4d-%2d-%2d", &y, &m, &d) == 3 && m >= 1 && m <= 12 && d >= 1 && d <= 31)
        return std::to_string(d) + " " + kMonths[m - 1] + " " + std::to_string(y);
    return iso;
}

// "/Images/001234.png" -> "Images/001234.png"; only a plain relative picture path of RetroAchievements is kept, anything else is dropped.
std::string imagePath(const std::string &raw) {
    std::string p = raw;
    while (!p.empty() && p[0] == '/') p.erase(0, 1);
    if (p.compare(0, 7, "Images/") != 0 && p.compare(0, 6, "Badge/") != 0 && p.compare(0, 8, "UserPic/") != 0) return std::string();
    for (char c : p)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '/' || c == '_' || c == '.')) return std::string();
    return p.find("..") == std::string::npos ? p : std::string();
}

// A badge name is digits (sometimes letters): anything else is dropped.
std::string badgeName(const std::string &raw) {
    for (char c : raw)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return std::string();
    return raw;
}

std::string niceTime(long long epochSeconds) {
    static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const std::time_t t = std::time_t(epochSeconds);
    std::tm local{};
    localtime_r(&t, &local);
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%d %s %02d:%02d", local.tm_mday, kMonths[local.tm_mon % 12], local.tm_hour, local.tm_min);
    return buffer;
}

bool parseSummary(const std::string &json, patsgui::RaProfile &out, std::string &error) {
    JsonValue root;
    std::string parseError;
    if (!parseJson(json, root, parseError) || !root.isObject()) { error = "RetroAchievements gave an answer that could not be read"; return false; }
    const std::string apiError = root["Error"].asString(root["error"].asString());
    if (!apiError.empty()) { error = apiError; return false; }

    out.points = root["TotalPoints"].type == JsonValue::Type::Null ? -1 : root["TotalPoints"].asInteger(-1);
    out.softcore = root["TotalSoftcorePoints"].type == JsonValue::Type::Null ? -1 : root["TotalSoftcorePoints"].asInteger(-1);

    out.rank = root["Rank"].type == JsonValue::Type::Null ? -1 : root["Rank"].asInteger(-1);
    if (out.rank <= 0) out.rank = -1;

    out.games.clear();
    const JsonValue &awarded = root["Awarded"];
    const JsonValue &played = root["RecentlyPlayed"];
    for (size_t i = 0; i < played.items.size() && i < 15; ++i) {
        const JsonValue &g = played.items[i];
        patsgui::RaRecentGame game;
        game.title = g["Title"].asString();
        game.console = g["ConsoleName"].asString();
        game.lastPlayed = niceDate(g["LastPlayed"].asString());
        game.icon = imagePath(g["ImageIcon"].asString());
        game.gameId = g["GameID"].asInteger(0);
        const JsonValue &award = awarded[g["GameID"].asString()];
        long long earned = award["NumAchieved"].asInteger(0);
        earned = std::max(earned, award["NumAchievedHardcore"].asInteger(0));
        game.earned = int(earned);
        game.total = int(award["NumPossibleAchievements"].asInteger(g["AchievementsTotal"].asInteger(0)));
        if (!game.title.empty()) out.games.push_back(game);
    }

    out.userPic = imagePath(root["UserPic"].asString());
    out.achievements.clear();
    const JsonValue &recent = root["RecentAchievements"];
    for (const auto &perGame : recent.members) {
        for (const auto &entry : perGame.second.members) {
            const JsonValue &a = entry.second;
            patsgui::RaRecentAchievement ach;
            ach.title = a["Title"].asString();
            ach.description = a["Description"].asString();
            ach.game = a["GameTitle"].asString();
            ach.badge = badgeName(a["BadgeName"].asString());
            ach.points = int(a["Points"].asInteger(0));
            ach.when = a["DateAwarded"].asString();           // sorted below by the raw ISO text, then shown nicely
            ach.hardcore = a["HardcoreAchieved"].asInteger(0) != 0 || a["HardcoreAchieved"].boolean;
            if (!ach.title.empty()) out.achievements.push_back(ach);
        }
    }
    std::stable_sort(out.achievements.begin(), out.achievements.end(),
                     [](const patsgui::RaRecentAchievement &x, const patsgui::RaRecentAchievement &y) { return x.when > y.when; });
    if (out.achievements.size() > 12) out.achievements.resize(12);
    for (patsgui::RaRecentAchievement &a : out.achievements) a.when = niceDate(a.when);
    return true;
}

bool parseGameList(const std::string &json, std::unordered_map<std::string, long long> &hashToGame, std::string &error) {
    JsonValue root;
    std::string parseError;
    if (!parseJson(json, root, parseError)) { error = "RetroAchievements gave an answer that could not be read"; return false; }
    if (root.isObject()) {   // an error answer is an object
        error = root["Error"].asString(root["error"].asString("RetroAchievements gave an unexpected answer"));
        return false;
    }
    if (!root.isArray()) { error = "RetroAchievements gave an unexpected answer"; return false; }
    hashToGame.clear();
    for (size_t i = 0; i < root.items.size(); ++i) {
        const JsonValue &g = root.items[i];
        const long long id = g["ID"].asInteger(0);
        if (id <= 0) continue;
        const JsonValue &hashes = g["Hashes"];
        for (size_t k = 0; k < hashes.items.size(); ++k) {
            std::string h = hashes.items[k].asString();
            std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (h.size() == 32) hashToGame[h] = id;
        }
    }
    return true;
}

bool parseGameProgress(const std::string &json, patsgui::RaGameProgress &out, std::string &error) {
    JsonValue root;
    std::string parseError;
    if (!parseJson(json, root, parseError) || !root.isObject()) { error = "RetroAchievements gave an answer that could not be read"; return false; }
    const std::string apiError = root["Error"].asString(root["error"].asString());
    if (!apiError.empty()) { error = apiError; return false; }
    out = patsgui::RaGameProgress();
    out.title = root["Title"].asString();
    for (const auto &entry : root["Achievements"].members) {
        const JsonValue &a = entry.second;
        patsgui::RaGameAchievement ach;
        ach.badge = badgeName(a["BadgeName"].asString());
        ach.title = a["Title"].asString();
        ach.description = a["Description"].asString();
        ach.points = int(a["Points"].asInteger(0));
        std::string date = a["DateEarnedHardcore"].asString();
        ach.hardcore = !date.empty();
        if (date.empty()) date = a["DateEarned"].asString();
        const std::string raw = date;
        ach.earned = raw.empty() ? std::string() : niceDate(raw);
        if (ach.title.empty()) continue;
        out.pointsTotal += ach.points;
        if (raw.empty()) {
            out.notAchieved.push_back(ach);
        } else {
            out.pointsEarned += ach.points;
            ach.earned = raw;   // kept raw until sorted
            out.achieved.push_back(ach);
        }
    }
    std::stable_sort(out.achieved.begin(), out.achieved.end(), [](const patsgui::RaGameAchievement &x, const patsgui::RaGameAchievement &y) { return x.earned > y.earned; });
    for (patsgui::RaGameAchievement &a : out.achieved) a.earned = niceDate(a.earned);
    std::stable_sort(out.notAchieved.begin(), out.notAchieved.end(), [](const patsgui::RaGameAchievement &x, const patsgui::RaGameAchievement &y) {
        return x.points != y.points ? x.points < y.points : x.title < y.title;
    });
    out.earned = int(out.achieved.size());
    out.total = int(out.achieved.size() + out.notAchieved.size());
    out.phase = out.total > 0 ? patsgui::RaGameProgress::Phase::Ready : patsgui::RaGameProgress::Phase::NoSet;
    return true;
}

}  // namespace RaProfile
