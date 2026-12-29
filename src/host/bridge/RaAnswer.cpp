#include "bridge/RaAnswer.h"

#include "api/JsonWriter.h"
#include "bridge/ApiGuiCalls.h"
#include "bridge/settings/RaProfile.h"

namespace apigui {

void writeAchievements(api::JsonWriter &j, const patsgui::RaGameProgress &progress) {
    j.key("title").value(progress.title).key("earned").value(long(progress.earned)).key("total").value(long(progress.total))
        .key("pointsEarned").value(long(progress.pointsEarned)).key("pointsTotal").value(long(progress.pointsTotal)).key("items").beginArray();
    auto item = [&](const patsgui::RaGameAchievement &a, bool earned) {
        j.beginObject().key("title").value(a.title).key("description").value(a.description).key("points").value(long(a.points)).key("earned").value(earned);
        if (earned && !a.earned.empty()) j.key("earnedOn").value(a.earned);
        if (earned) j.key("hardcore").value(a.hardcore);
        if (!a.badge.empty()) j.key("imageUrl").value(raImageUrl("Badge/" + a.badge + (earned ? ".png" : "_lock.png")));
        j.endObject();
    };
    for (const auto &a : progress.achieved) item(a, true);
    for (const auto &a : progress.notAchieved) item(a, false);
    j.endArray();
}

bool savedAchievements(const RaFiles::Paths &paths, const std::string &path, std::string &body, long long *fetched) {
    const long long id = RaFiles::rememberedGame(paths, path);
    RaFiles::AccountRecord account;
    if (id <= 0 || !RaFiles::loadAccount(paths, account) || account.user.empty()) return false;
    long long fetchedAt = 0;
    std::string json, why;
    patsgui::RaGameProgress progress;
    if (!RaFiles::loadStamped(RaFiles::gameCachePath(paths, account.user, id), fetchedAt, json) || !RaProfile::parseGameProgress(json, progress, why) || progress.phase != patsgui::RaGameProgress::Phase::Ready) return false;
    api::JsonWriter j;
    j.beginObject().key("phase").value("ready").key("saved").value(true).key("fetchedAt").value(fetchedAt);
    writeAchievements(j, progress);
    j.endObject();
    body = j.str();
    if (fetched) *fetched = fetchedAt;
    return true;
}

}  // namespace apigui
