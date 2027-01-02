#include "TheGamesDbBoxart.h"
#include "RegionOrder.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <unistd.h>

#include "DebugLog.h"
#include "Downloader.h"
#include "ScreenScraperNames.h"
#include "TheGamesDbPlatforms.h"

namespace TheGamesDbBoxart {
namespace {

// Below this the run stops asking: the allowance is shared with the disc and screenshot lookups, which should keep working.
constexpr long long kReserve = 50;
long long g_allowance = -1;
std::map<std::string, std::string> g_platformIds;   // system key -> TheGamesDB platform id (this session)

std::string readText(const std::string &path, size_t limit) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    std::string text = out.str();
    if (text.size() > limit) text.clear();
    return text;
}

bool answerOk(const JsonValue &json) {
    return json.isObject() && json["code"].asInteger() == 200 && json["status"].asString() == "Success";
}

// The regions of TheGamesDB (docs/THEGAMEDB.md): 1 NTSC, 2 NTSC-U, 3 NTSC-C, 4 NTSC-J, 5 NTSC-K, 6/7/8 PAL, 9 Other.
// The order to prefer for a title that names its region; empty = no preference.
std::vector<int> regionOrderFor(const std::string &title) {
    if (!regions::artFromFile()) {   // the order chosen in the settings
        std::vector<int> ids;
        const std::string order = regions::order();
        for (size_t at = 0; at < order.size(); at += 3) {
            const std::string code = order.substr(at, 2);
            for (int id : code == "eu" ? std::vector<int>{6, 7, 8} : code == "us" ? std::vector<int>{2, 1, 3} : std::vector<int>{4}) ids.push_back(id);
        }
        ids.push_back(5);
        ids.push_back(9);
        return ids;
    }
    auto has = [&](const char *tag) { return title.find(tag) != std::string::npos; };
    if (has("(Europe") || has("(Australia") || has("(Germany") || has("(France") || has("(Spain") || has("(Italy")) return {6, 7, 8, 2, 1, 4, 5, 3, 9};
    if (has("(USA") || has("(Canada") || has("(Brazil")) return {2, 1, 3, 6, 7, 8, 4, 5, 9};
    if (has("(Japan") || has("(Asia") || has("(Taiwan") || has("(Hong Kong")) return {4, 5, 1, 2, 6, 7, 8, 3, 9};
    if (has("(Korea")) return {5, 4, 2, 1, 6, 7, 8, 3, 9};
    return {};
}

}  // namespace

std::vector<std::string> matchingGameIds(const JsonValue &search, const std::string &platformId, const std::string &title) {
    struct Hit { std::string id; int region; int titleOrder; size_t position; };
    std::vector<Hit> hits;
    const std::string wanted = ScreenScraperNames::titleKey(ScreenScraperNames::searchTitle(title));
    if (wanted.empty()) return {};
    const std::vector<int> order = regionOrderFor(title);
    const JsonValue &games = search["data"]["games"];
    for (size_t i = 0; i < games.items.size(); ++i) {
        const JsonValue &game = games.items[i];
        if (!game.isObject() || game["platform"].asString() != platformId) continue;
        const std::string id = game["id"].asString();
        if (id.empty()) continue;
        int titleOrder = ScreenScraperNames::titleKey(game["game_title"].asString()) == wanted ? 0 : -1;
        if (titleOrder < 0) {
            const JsonValue &alternates = game["alternates"];
            for (const JsonValue &alternate : alternates.items)
                if (ScreenScraperNames::titleKey(alternate.asString()) == wanted) { titleOrder = 1; break; }
        }
        if (titleOrder < 0) continue;
        int region = 100;
        const long long regionId = game["region_id"].asInteger(0);
        for (size_t r = 0; r < order.size(); ++r)
            if (order[r] == regionId) region = int(r);
        hits.push_back({id, region, titleOrder, i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.titleOrder != b.titleOrder) return a.titleOrder < b.titleOrder;   // the game's own title before an entry that only lists it as an alternate
        if (a.region != b.region) return a.region < b.region;
        return a.position < b.position;
    });
    std::vector<std::string> ids;
    for (const Hit &h : hits)
        if (std::find(ids.begin(), ids.end(), h.id) == ids.end()) ids.push_back(h.id);
    return ids;
}

std::string regionOfGame(const JsonValue &search, const std::string &id) {
    for (const JsonValue &game : search["data"]["games"].items) {
        if (!game.isObject() || game["id"].asString() != id) continue;
        switch (game["region_id"].asInteger(0)) {   // the regions of TheGamesDB, see above
        case 1: case 2: return "us";
        case 4: return "jp";
        case 6: case 7: case 8: return "eu";
        default: return std::string();
        }
    }
    return std::string();
}

bool pickFrontBoxart(const JsonValue &images, const std::vector<std::string> &ids, std::string &baseUrl, std::string &filename) {
    std::string base = images["data"]["base_url"]["original"].asString();
    if (base.compare(0, 8, "https://") != 0) return false;
    const size_t hostEnd = base.find('/', 8);
    if (base.substr(8, hostEnd == std::string::npos ? std::string::npos : hostEnd - 8) != "cdn.thegamesdb.net") return false;
    if (base.back() != '/') base.push_back('/');
    for (const std::string &id : ids) {
        for (const JsonValue &image : images["data"]["images"][id].items) {
            if (image["type"].asString() != "boxart" || image["side"].asString() != "front") continue;
            const std::string name = image["filename"].asString();
            if (name.empty() || name[0] == '/' || name.find("..") != std::string::npos) continue;
            baseUrl = base;
            filename = name;
            return true;
        }
    }
    return false;
}

long long remainingAllowance(const JsonValue &answer) {
    const JsonValue &value = answer["remaining_monthly_allowance"];
    return value.type == JsonValue::Type::Null ? -1 : value.asInteger(-1);
}

long long lastKnownAllowance() { return g_allowance; }

namespace {
// The shared search. With `all`, the covers are listed and nothing is downloaded (`destination` is then the scratch file for the answers).
Outcome run(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &title,
            const std::string &destination, std::string &note, std::vector<Cover> *all, const std::string &refId,
            const std::string &onlyRegion = std::string(), std::string *region = nullptr) {
    const char *platformName = theGamesDbPlatformName(systemKey);
    if (!platformName) { note = "TheGamesDB has no platform for this system"; return Outcome::NoMatch; }
    if (g_allowance >= 0 && g_allowance < kReserve) { note = "the monthly allowance of TheGamesDB is nearly used"; return Outcome::LimitReached; }

    const std::string key = Downloader::encodeComponent(apiKey);
    const std::string scratch = destination + ".json";
    // One JSON request; the answer is checked, the allowance noted, the HTTP status handed back for the caller's decision.
    auto ask = [&](const std::string &url, size_t limit, JsonValue &out, int &status) {
        status = 0;
        const bool got = downloader.fetchWithStatus(url, scratch, status, 25, nullptr, limit, false);
        const std::string body = got ? readText(scratch, limit) : std::string();
        unlink(scratch.c_str());
        std::string error;
        if (!got || status != 200 || !parseJson(body, out, error) || !answerOk(out)) return false;
        const long long left = remainingAllowance(out);
        if (left >= 0) g_allowance = left;
        return true;
    };
    auto failure = [&](int status) {
        if (status == 403 || status == 429) { note = "TheGamesDB refused the request (limit reached or key not accepted)"; return Outcome::LimitReached; }
        note = status == 0 ? "TheGamesDB could not be reached" : "TheGamesDB gave no usable answer";
        return Outcome::Failed;
    };

    int status = 0;
    JsonValue answer;
    std::string platformId;
    const auto known = g_platformIds.find(systemKey);
    if (known != g_platformIds.end()) platformId = known->second;
    else {
        if (!ask("https://api.thegamesdb.net/v1/Platforms/ByPlatformName?apikey=" + key + "&name=" + Downloader::encodeComponent(platformName), 256u * 1024u, answer, status))
            return failure(status);
        const JsonValue &platforms = answer["data"]["platforms"];
        for (const JsonValue &platform : platforms.items)
            if (platform["name"].asString() == platformName) { platformId = platform["id"].asString(); break; }
        g_platformIds[systemKey] = platformId;
    }
    if (platformId.empty()) { note = "TheGamesDB does not know the platform"; return Outcome::NoMatch; }

    std::vector<std::string> ids;
    if (!refId.empty()) {   // the user's: this game, not a search by title
        ids.push_back(refId);
        answer = JsonValue();
    } else {
    const std::string query = ScreenScraperNames::searchTitle(title);
    if (query.empty()) { note = "no title to search for"; return Outcome::NoMatch; }
    if (!ask("https://api.thegamesdb.net/v1.1/Games/ByGameName?apikey=" + key + "&name=" + Downloader::encodeComponent(query) +
                 "&fields=alternates&filter%5Bplatform%5D=" + platformId, 512u * 1024u, answer, status))
        return failure(status);
    ids = matchingGameIds(answer, platformId, title);
    if (ids.empty()) { note = "no entry of that title on the platform"; return Outcome::NoMatch; }
    if (!onlyRegion.empty()) {
        ids.erase(std::remove_if(ids.begin(), ids.end(), [&](const std::string &id) { return !regions::fits(regionOfGame(answer, id), onlyRegion); }), ids.end());
        if (ids.empty()) { note = "no entry of that region"; return Outcome::NoMatch; }
    }
    }
    if (ids.size() > 8) ids.resize(8);
    const JsonValue search = answer;   // the answer below replaces `answer`; the entries' titles come from this one

    std::string idList;
    for (const std::string &id : ids) idList += (idList.empty() ? "" : ",") + id;
    if (!ask("https://api.thegamesdb.net/v1/Games/Images?apikey=" + key + "&games_id=" + Downloader::encodeComponent(idList) +
                 "&filter%5Btype%5D=boxart", 256u * 1024u, answer, status))
        return failure(status);
    if (all) {
        std::map<std::string, std::string> titles;
        for (const JsonValue &game : search["data"]["games"].items) titles[game["id"].asString()] = game["game_title"].asString();
        if (!listFrontBoxart(answer, ids, titles, *all) || all->empty()) { note = "the entry has no front cover"; return Outcome::NoMatch; }
        note = "found at TheGamesDB";
        return Outcome::Found;
    }
    std::string baseUrl, filename;
    std::string chosen;   // the first with a front cover
    for (const std::string &id : ids)
        if (pickFrontBoxart(answer, {id}, baseUrl, filename)) { chosen = id; break; }
    if (chosen.empty()) { note = "the entry has no front cover"; return Outcome::NoMatch; }
    if (region) *region = refId.empty() ? regionOfGame(search, chosen) : onlyRegion;

    std::string encoded;   // the file name goes into the URL path: unreserved characters and slashes only
    for (char c : filename) {
        if (c == '/') encoded.push_back('/');
        else encoded += Downloader::encodeComponent(std::string(1, c));
    }
    const std::string url = baseUrl + encoded;
    if (!Downloader::safeUrl(url)) { note = "the image address was refused"; return Outcome::Failed; }
    int imageStatus = 0;
    if (!downloader.fetchWithStatus(url, destination, imageStatus, 45, nullptr, 12u * 1024u * 1024u, true) || imageStatus != 200) {
        unlink(destination.c_str());
        note = "the cover could not be downloaded";
        return Outcome::Failed;
    }
    note = "found at TheGamesDB";
    return Outcome::Found;
}
}  // namespace

bool listFrontBoxart(const JsonValue &images, const std::vector<std::string> &ids, const std::map<std::string, std::string> &titles, std::vector<Cover> &out) {
    auto baseOf = [&](const char *size, std::string &base) {
        base = images["data"]["base_url"][size].asString();
        if (base.compare(0, 8, "https://") != 0) return false;
        const size_t hostEnd = base.find('/', 8);
        if (base.substr(8, hostEnd == std::string::npos ? std::string::npos : hostEnd - 8) != "cdn.thegamesdb.net") return false;
        if (base.back() != '/') base.push_back('/');
        return true;
    };
    std::string original, thumb;
    if (!baseOf("original", original)) return false;
    if (!baseOf("thumb", thumb)) thumb = original;
    auto encode = [](const std::string &name) {
        std::string encoded;   // the file name goes into the URL path: unreserved characters and slashes only
        for (char c : name) {
            if (c == '/') encoded.push_back('/');
            else encoded += Downloader::encodeComponent(std::string(1, c));
        }
        return encoded;
    };
    std::vector<std::string> seenTitles;
    for (const std::string &id : ids) {
        const auto t = titles.find(id);
        if (t != titles.end() && std::find(seenTitles.begin(), seenTitles.end(), t->second) == seenTitles.end()) seenTitles.push_back(t->second);
    }
    for (const std::string &id : ids) {
        const auto t = titles.find(id);
        for (const JsonValue &image : images["data"]["images"][id].items) {
            if (image["type"].asString() != "boxart" || image["side"].asString() != "front") continue;
            const std::string name = image["filename"].asString();
            if (name.empty() || name[0] == '/' || name.find("..") != std::string::npos) continue;
            Cover cover;
            cover.url = original + encode(name);
            cover.thumbUrl = thumb + encode(name);
            if (!Downloader::safeUrl(cover.url) || !Downloader::safeUrl(cover.thumbUrl)) continue;
            if (seenTitles.size() > 1 && t != titles.end()) cover.note = t->second;   // several entries: their titles tell them apart
            out.push_back(cover);
        }
    }
    return true;
}

Outcome fetch(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &title,
              const std::string &destination, std::string &note, const std::string &refId, const std::string &onlyRegion, std::string *region) {
    return run(downloader, apiKey, systemKey, title, destination, note, nullptr, refId, onlyRegion, region);
}

Outcome candidates(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &title,
                   const std::string &scratch, std::vector<Cover> &out, std::string &note, const std::string &refId) {
    return run(downloader, apiKey, systemKey, title, scratch, note, &out, refId);
}

Outcome search(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &query, bool anyPlatform,
               const std::string &scratch, std::vector<SourceMatch> &out, std::string &note) {
    const char *platformName = theGamesDbPlatformName(systemKey);
    if (!platformName && !anyPlatform) { note = "TheGamesDB has no platform for this system"; return Outcome::NoMatch; }
    if (g_allowance >= 0 && g_allowance < kReserve) { note = "the monthly allowance of TheGamesDB is nearly used"; return Outcome::LimitReached; }
    const std::string key = Downloader::encodeComponent(apiKey);
    int status = 0;
    const auto ask = [&](const std::string &url, size_t limit, JsonValue &answer) {
        status = 0;
        const bool got = downloader.fetchWithStatus(url, scratch, status, 25, nullptr, limit, false);
        const std::string body = got ? readText(scratch, limit) : std::string();
        unlink(scratch.c_str());
        std::string error;
        if (!got || status != 200 || !parseJson(body, answer, error) || !answerOk(answer)) return false;
        const long long left = remainingAllowance(answer);
        if (left >= 0) g_allowance = left;
        return true;
    };
    const auto failure = [&] {
        if (status == 403 || status == 429) { note = "TheGamesDB refused the request (limit reached or key not accepted)"; return Outcome::LimitReached; }
        note = status == 0 ? "TheGamesDB could not be reached" : "TheGamesDB gave no usable answer";
        return Outcome::Failed;
    };

    JsonValue answer;
    std::string platformId;
    if (platformName) {
        const auto known = g_platformIds.find(systemKey);
        if (known != g_platformIds.end()) platformId = known->second;
        else {
            if (!ask("https://api.thegamesdb.net/v1/Platforms/ByPlatformName?apikey=" + key + "&name=" + Downloader::encodeComponent(platformName),
                     256u * 1024u, answer)) return failure();
            for (const JsonValue &platform : answer["data"]["platforms"].items)
                if (platform["name"].asString() == platformName) { platformId = platform["id"].asString(); break; }
            g_platformIds[systemKey] = platformId;
        }
    }
    if (!ask("https://api.thegamesdb.net/v1.1/Games/ByGameName?apikey=" + key + "&name=" + Downloader::encodeComponent(query) + "&include=platform" +
                 (anyPlatform || platformId.empty() ? std::string() : "&filter%5Bplatform%5D=" + platformId), 512u * 1024u, answer))
        return failure();
    const JsonValue &platforms = answer["include"]["platform"]["data"];
    for (const JsonValue &game : answer["data"]["games"].items) {
        if (!game.isObject() || game["id"].asInteger(0) <= 0 || out.size() >= 20) continue;
        SourceMatch match;
        match.id = game["id"].asInteger(0);
        match.platformId = game["platform"].asInteger(0);
        match.platform = platforms[game["platform"].asString()]["name"].asString();
        if (match.platform.empty() && game["platform"].asString() == platformId && platformName) match.platform = platformName;
        match.name = game["game_title"].asString();
        const std::string released = game["release_date"].asString();
        if (released.size() >= 4 && released.find_first_not_of("0123456789") >= 4) match.year = released.substr(0, 4);
        out.push_back(match);
    }
    return out.empty() ? Outcome::NoMatch : Outcome::Found;
}

}  // namespace TheGamesDbBoxart
