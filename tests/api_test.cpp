// Host-side checks for src/api: the token, api.txt, the JSON writer, the wrong-token limits, the Host rule, the request handling and the
// device status. No network: Api::handle takes a Request and answers a Response.
// Build and run:  make -C tests

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <functional>
#include <set>
#include <sstream>
#include <string>

#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "MiniJson.h"
#include "RegionOrder.h"
#include "api/GameRefreshState.h"
#include "api/ApiConfig.h"
#include "api/ApiCore.h"
#include "api/KeyInput.h"
#include "api/Backup.h"
#include "api/ApiToken.h"
#include "api/Bios.h"
#include "api/DirInstall.h"
#include "api/Events.h"
#include "api/GameFiles.h"
#include "api/Hash.h"
#include "api/Uploads.h"
#include "api/DeviceStatus.h"
#include "api/GuessLimiter.h"
#include "api/HostCheck.h"
#include "api/JsonWriter.h"
#include "api/ApiLibrary.h"
#include "api/LibrarySource.h"
#include "api/CurationStore.h"
#include "api/LaunchInbox.h"
#include "api/PlayControl.h"
#include "api/GuiCall.h"
#include "api/FileIni.h"
#include "api/IconSource.h"
#include "api/MemoryPlaylists.h"
#include "api/MisterFacts.h"
#include "api/Refresh.h"
#include <thread>
#include <chrono>

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-96s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

std::string header(const api::Response &r, const std::string &name) {
    for (const auto &h : r.headers)
        if (h.first == name) return h.second;
    return std::string();
}

struct FakeStatus : api::StatusSource {
    api::StatusSnapshot snapshot;
    api::StatusSnapshot read() override { return snapshot; }
};

void tokenChecks() {
    std::printf("-- token\n");
    std::set<std::string> seen;
    bool allValid = true;
    for (int i = 0; i < 200; ++i) {
        const std::string t = api::makeToken();
        allValid = allValid && api::validToken(t) && t.size() == 8;
        seen.insert(t);
    }
    check(allValid, "a made token is eight characters of the alphabet");
    check(seen.size() > 195, "made tokens differ");
    check(api::tokenMatches("K7M29QXA", "K7M29QXA"), "the same token matches");
    check(api::tokenMatches("K7M29QXA", "k7m2 9qxa"), "case and a space are ignored");
    check(api::tokenMatches("K7M29QXA", "K7M2-9QXA"), "a hyphen is ignored");
    check(!api::tokenMatches("K7M29QXA", "K7M29QXB"), "a different last character does not match");
    check(!api::tokenMatches("K7M29QXA", "K7M29QX"), "a shorter token does not match");
    check(!api::tokenMatches("K7M29QXA", "K7M29QXAA"), "a longer token does not match");
    check(!api::tokenMatches("K7M29QXA", ""), "an empty token does not match");
    check(!api::tokenMatches("", ""), "no stored token matches nothing");
    check(api::groupedToken("K7M29QXA") == "K7M2 9QXA", "the token is shown in two groups of four");
    check(!api::validToken("K7M29QX0"), "0 is not in the alphabet");
    check(!api::validToken("K7M29QXI"), "I is not in the alphabet");
    check(api::validToken("k7m2 9qxa"), "a typed form is valid");
}

void configChecks() {
    std::printf("-- api.txt\n");
    api::ApiConfig c;
    check(api::parseConfig("token=K7M29QXA\nport=8080\ncontrol=1\nmanage=0\nmcp=0\n", c), "a full file parses");
    check(c.token == "K7M29QXA" && c.port == 8080 && c.allowControl && !c.allowManageGames && !c.mcp, "its values are read");
    check(api::parseConfig("# a comment\n token = k7m2 9qxa \n", c), "comments, spaces and a typed token are accepted");
    check(c.token == "K7M29QXA" && c.port == 8080 && !c.allowControl && c.mcp, "the defaults are port 8080, read only, MCP on");
    check(!api::parseConfig("port=8080\n", c), "no token: broken");
    check(!api::parseConfig("token=bad\n", c), "a bad token: broken");
    check(!api::parseConfig("token=K7M29QXA\nport=80\n", c), "a port below 1024: broken");
    check(!api::parseConfig("token=K7M29QXA\nport=70000\n", c), "a port above 65535: broken");
    check(!api::parseConfig("token=K7M29QXA\nport=80x\n", c), "a port that is not a number: broken");
    check(api::parseConfig("token=K7M29QXA\nfuture=1\n", c), "an unknown key is ignored");

    const std::string file = "/tmp/api_test_" + std::to_string(getpid()) + ".txt";
    std::remove(file.c_str());
    api::ApiConfig loaded;
    check(api::loadConfig(file, loaded) == api::LoadResult::Missing, "no file: the API is off");
    api::ApiConfig mine;
    mine.token = "K7M29QXA";
    mine.port = 9090;
    mine.allowControl = true;
    check(api::saveConfig(file, mine), "a config is saved");
    struct stat st;
    check(stat(file.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600, "the file is readable by its owner only");
    check(api::loadConfig(file, loaded) == api::LoadResult::Ok && loaded == mine, "it reads back the same");
    check(access((file + ".new").c_str(), F_OK) != 0, "no temporary file is left");
    { std::ofstream out(file); out << "token=nope\n"; }
    check(api::loadConfig(file, loaded) == api::LoadResult::Broken, "a broken file is reported as broken, not missing");
    api::ApiConfig bad = mine;
    bad.port = 22;
    check(!api::saveConfig(file, bad), "a port below 1024 is not saved");
    std::remove(file.c_str());
}

void jsonChecks() {
    std::printf("-- json\n");
    api::JsonWriter j;
    j.beginObject().key("a").value("x\"y\n").key("n").value(3).key("t").value(true).key("z").null()
        .key("list").beginArray().value(1).value("two").beginObject().key("k").value(false).endObject().endArray().endObject();
    check(j.str() == "{\"a\":\"x\\\"y\\n\",\"n\":3,\"t\":true,\"z\":null,\"list\":[1,\"two\",{\"k\":false}]}", "commas, quotes and nesting");
    check(api::JsonWriter::escape(std::string("\x01")) == "\\u0001", "a control character is escaped");
    check(api::JsonWriter::escape("Müller") == "Müller", "UTF-8 stays as it is");
}

void limiterChecks() {
    std::printf("-- wrong-token limits\n");
    api::GuessLimiter l;
    double now = 1000;
    check(!l.check("1.1.1.1", now).locked, "a new address is not locked");
    bool lockedEarly = false;
    for (int i = 0; i < 4; ++i) lockedEarly = lockedEarly || l.wrong("1.1.1.1", now += 1).locked;
    check(!lockedEarly, "four wrong tokens in a minute lock nobody");
    check(l.wrong("1.1.1.1", now += 1).locked, "the fifth wrong token locks the address");
    api::GuessLimiter::Verdict v = l.check("1.1.1.1", now + 10);
    check(v.locked && v.retryAfter > 280 && v.retryAfter <= 300, "it stays locked and says for how long");
    check(!l.check("2.2.2.2", now + 10).locked, "another address is not locked");
    check(!l.check("1.1.1.1", now + 301).locked, "the lock ends after five minutes");

    api::GuessLimiter slow;
    now = 5000;
    for (int i = 0; i < 4; ++i) slow.wrong("3.3.3.3", now += 20);   // 4 wrong, spread over more than a minute: never five within one
    check(!slow.check("3.3.3.3", now).locked, "wrong tokens spread over minutes do not lock");

    api::GuessLimiter many;
    now = 9000;
    api::GuessLimiter::Verdict last;
    for (int i = 0; i < 30; ++i) last = many.wrong("10.0.0." + std::to_string(i), now += 0.5);
    check(last.delayMs == 1000, "30 wrong tokens from all addresses in a minute make the next answers wait a second");
    api::GuessLimiter::Verdict early = api::GuessLimiter().wrong("9.9.9.9", 1);
    check(early.delayMs == 0, "one wrong token does not wait");
    api::GuessLimiter flood;
    now = 20000;
    for (int i = 0; i < 2000; ++i) flood.wrong("172.16." + std::to_string(i / 250) + "." + std::to_string(i % 250), now += 0.01);
    check(!flood.check("172.16.0.0", now).locked, "a flood of addresses stays bounded and nobody is locked by it");
}

void hostChecks() {
    std::printf("-- Host header\n");
    const std::vector<std::string> names = {"mister"};
    check(api::hostAllowed("192.168.1.20:8080", names), "an IPv4 address with a port");
    check(api::hostAllowed("192.168.1.20", names), "an IPv4 address");
    check(api::hostAllowed("[fe80::1]:8080", names), "an IPv6 address");
    check(api::hostAllowed("mister.local:8080", names), "mister.local");
    check(api::hostAllowed("MiSTer", names), "the host name, any case");
    check(api::hostAllowed("othername.local", {"othername"}), "the configured host name with .local");
    check(api::hostAllowed("", names), "no Host header (HTTP/1.0)");
    check(!api::hostAllowed("evil.example", names), "another name is refused (DNS rebinding)");
    check(!api::hostAllowed("evil.example:8080", names), "another name with a port is refused");
    check(!api::hostAllowed("192.168.1.20.evil.example", names), "an IP address as the start of a name is refused");
    check(!api::hostAllowed("999.1.1", names), "three numbers are not an address");
}

api::Request get(const std::string &path, const std::string &token = std::string(), const std::string &remote = "10.0.0.5") {
    api::Request r;
    r.method = "GET";
    r.path = path;
    r.host = "192.168.1.20:8080";
    r.authorization = token.empty() ? std::string() : "Bearer " + token;
    r.remote = remote;
    return r;
}

void apiChecks() {
    std::printf("-- requests\n");
    auto fake = std::make_shared<FakeStatus>();
    double clock = 100;
    api::ApiSettings settings;
    settings.version = "9.9.9";
    settings.openApi = "openapi: 3.1.0\n";
    settings.hostNames = {"mister"};
    settings.now = [&clock] { return clock; };
    api::Api a(settings, fake);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.allowControl = true;
    a.setConfig(config);

    api::Response r = a.handle(get("/api/v1"));
    check(r.status == 200 && has(r.body, "\"authRequired\":true") && has(r.body, "\"version\":\"9.9.9\""), "GET /api/v1 answers without a token");
    check(has(r.body, "\"control\":true") && has(r.body, "\"manageGames\":false") && has(r.body, "\"mcp\":true"), "it reports what is switched on");
    check(r.contentType == "application/json" && header(r, "Cache-Control") == "no-store", "JSON, never cached");

    r = a.handle(get("/api/v1/openapi.yaml"));
    check(r.status == 200 && r.contentType == "application/yaml" && r.body == "openapi: 3.1.0\n", "the contract is served without a token");

    r = a.handle(get("/api/v1/status"));
    check(r.status == 401 && has(r.body, "\"code\":\"unauthorized\"") && header(r, "WWW-Authenticate") == "Bearer", "status without a token: 401 with the problem form");
    check(r.contentType == "application/problem+json", "the problem is application/problem+json");

    fake->snapshot.coreName = "PSX";
    fake->snapshot.guiShowing = false;
    fake->snapshot.kiosk = true;
    r = a.handle(get("/api/v1/status", "k7m2 9qxa"));
    check(r.status == 200 && has(r.body, "\"gui\":\"away\"") && has(r.body, "\"name\":\"PSX\"") && has(r.body, "\"kiosk\":true"), "status with the token (typed form)");
    check(has(r.body, "\"libraryScan\":\"idle\"") && has(r.body, "\"system\":null"), "jobs idle, no game record yet");

    api::Request post = get("/api/v1/status", "K7M29QXA");
    post.method = "POST";
    r = a.handle(post);
    check(r.status == 405 && header(r, "Allow") == "GET", "POST is not allowed");

    r = a.handle(get("/api/v1/nothing", "K7M29QXA"));
    check(r.status == 404 && has(r.body, "\"code\":\"not_found\""), "an unknown path under /api/v1 with a token: 404");
    r = a.handle(get("/api/v1/nothing"));
    check(r.status == 401, "the same without a token: 401, so the surface is not mapped");
    r = a.handle(get("/elsewhere"));
    check(r.status == 404, "a path outside the API: 404");

    api::Request evil = get("/api/v1");
    evil.host = "evil.example";
    r = a.handle(evil);
    check(r.status == 421, "a foreign Host name: 421");

    // Wrong tokens: five lock the address; a missing token does not count.
    api::Api b(settings, fake);
    b.setConfig(config);
    int missing = 0;
    for (int i = 0; i < 10; ++i) missing += b.handle(get("/api/v1/status")).status == 401;
    check(missing == 10, "ten requests without a token stay 401 (a missing token is not a guess)");
    int wrong401 = 0;
    for (int i = 0; i < 5; ++i) wrong401 += b.handle(get("/api/v1/status", "AAAAAAAA", "10.0.0.9")).status == 401;
    check(wrong401 == 5, "five wrong tokens answer 401");
    r = b.handle(get("/api/v1/status", "AAAAAAAA", "10.0.0.9"));
    check(r.status == 429 && header(r, "Retry-After") == "300" && has(r.body, "rate_limited"), "the sixth is refused: 429, Retry-After 300");
    r = b.handle(get("/api/v1/status", "K7M29QXA", "10.0.0.9"));
    check(r.status == 429, "even the right token is refused from the locked address");
    r = b.handle(get("/api/v1/status", "K7M29QXA", "10.0.0.10"));
    check(r.status == 200, "the right token works from another address");
    clock += 301;
    r = b.handle(get("/api/v1/status", "K7M29QXA", "10.0.0.9"));
    check(r.status == 200, "the lock ends after five minutes");

    api::ApiConfig renewed = config;
    renewed.token = "ZZZZ2222";
    b.setConfig(renewed);
    check(b.handle(get("/api/v1/status", "K7M29QXA")).status == 401 && b.handle(get("/api/v1/status", "ZZZZ2222")).status == 200, "a new token (the API switched off and on) replaces the old one");
}


struct FakeLibrary : api::LibrarySource {
    int calls = 0;
    std::vector<api::LibSystem> systems() override {
        return {{"Genesis", "Consoles", false, 3, false, true}, {"NES", "Consoles", false, 120, false, true}, {"Neo Geo CD", "Consoles", true, 1, false, false}};
    }
    bool gameInfoAvailable() override { return true; }
    std::string overview(const std::string &, const api::LibGame &game) override {
        return game.path == "/g/Sonic.md" ? "A hedgehog runs.\nFast." : "";
    }
    bool art(const std::string &, const api::LibGame &game, const std::string &kind, const std::string &size, int index, std::string &bytes, std::string &mime) override {
        if (game.path != "/g/Sonic.md") return false;
        if (kind == "screenshot" && index > 1) return false;
        bytes = "PIC-" + kind + "-" + size + "-" + std::to_string(index);
        mime = "image/png";
        return true;
    }
    std::vector<api::LibGame> gamesOf(const std::string &system, bool withFacts = false) override {
        ++calls;
        if (system == "Genesis") {
            std::vector<api::LibGame> g = {{"/g/Sonic.md", "Sonic The Hedgehog", {}, {}},
                                           {"/g/SoR-eu.md", "Streets of Rage", {{"/g/SoR-eu.md", "Europe"}, {"/g/SoR-us.md", "USA"}}, {}}};
            if (withFacts) {
                g[0].facts = {true, "Sonic Team", "Sega", "Platform", "1991", "1", "4.5", "900"};
                g[1].facts = {true, "Sega", "Sega", "Beat 'em up", "1991", "2", "", ""};
            }
            return g;
        }
        if (system == "NES") {
            std::vector<api::LibGame> many;
            for (int i = 0; i < 120; ++i) many.push_back({"/g/nes" + std::to_string(i) + ".nes", "Sonic Clone " + std::to_string(i), {}, {}});
            return many;
        }
        if (system == "Neo Geo CD") return {{"/g/ng/Metal Slug", "Metal Slug", {}, {}}};
        return {};
    }
    api::RaRom raRom(const std::string &, const std::string &path) override { return {"_Console/Genesis", path}; }
    std::vector<std::string> favoritePaths() override { return {"/g/SoR-us.md"}; }
    std::vector<std::string> recentPaths() override { return {"/g/Sonic.md"}; }
    long long fileSize(const std::string &path) override { return path == "/g/ng/Metal Slug" ? -1 : 1024; }
};

api::Request getq(const std::string &path, std::map<std::string, std::string> query) {
    api::Request r = get(path, "K7M29QXA");
    r.query = std::move(query);
    return r;
}

void libraryChecks() {
    std::printf("-- library\n");
    auto fake = std::make_shared<FakeStatus>();
    auto lib = std::make_shared<FakeLibrary>();
    api::ApiSettings settings;
    settings.version = "9.9.9";
    settings.hostNames = {"mister"};
    api::Api a(settings, fake, lib);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);

    {
        api::Response r = a.handle(get("/api/v1/library/taste", "K7M29QXA"));
        check(r.status == 200 && has(r.body, "\"basedOn\":{\"favorites\":1,\"recent\":1}") && has(r.body, "\"withFacts\":2") && has(r.body, "\"value\":\"Genesis\",\"count\":2") &&
              has(r.body, "\"value\":\"Platform\"") && has(r.body, "Beat 'em up") && has(r.body, "\"value\":\"1990s\",\"count\":2") && has(r.body, "\"players\":[") && has(r.body, "Sonic Team") && !has(r.body, "/g/"), "taste: counts over favorites and recent, a version of a favorite counts for its game, no paths");
        api::Request q = get("/api/v1/library/taste", "K7M29QXA");
        q.query["top"] = "1";
        check(a.handle(q).status == 200, "top=1");
        q.query["top"] = "99";
        check(a.handle(q).status == 400, "top out of range: 400");
        check(a.handle(get("/api/v1/library/taste", "WRONG123")).status == 401, "taste needs the token");
    }
    {
        // "FireRed" finds "Fire Red", "Pokémon" finds "Pokemon": the query is compared without spaces and accents.
        api::Request q = get("/api/v1/games", "K7M29QXA");
        q.query["q"] = "sonicthe";
        check(has(a.handle(q).body, "Sonic The Hedgehog"), "search: 'sonicthe' finds 'Sonic The Hedgehog' (spaces ignored, 4+ letters)");
        q.query["q"] = "Sónic";
        q.query["system"] = "genesis";
        check(has(a.handle(q).body, "Sonic The Hedgehog"), "search: an accent in the query is folded");
        q.query["q"] = "sonicx";
        check(has(a.handle(q).body, "\"total\":0"), "search: no false match");
        api::Request p = get("/api/v1/games/resolve", "K7M29QXA");
        p.method = "POST";
        p.body = "{\"titles\":[\"StreetsOfRage\",\"Sónic the hedgehog\"]}";
        api::Response r = a.handle(p);
        check(has(r.body, "Streets of Rage") && has(r.body, "Sonic The Hedgehog"), "resolve: a title written together or with an accent is found");
    }
    {
        const std::string sonic = api::gameIdOf("/g/Sonic.md");
        api::Response r = a.handle(get("/api/v1/games/genesis/" + sonic + "/art", "K7M29QXA"));
        check(r.status == 200 && r.contentType == "image/png" && r.body == "PIC-cover-grid-0", "a cover: the file's bytes, its type, size grid by default");
        api::Request q = get("/api/v1/games/genesis/" + sonic + "/art", "K7M29QXA");
        q.query["size"] = "detail";
        check(a.handle(q).body == "PIC-cover-detail-0", "size=detail");
        q.query["size"] = "huge";
        check(a.handle(q).status == 400, "an unknown size: 400");
        r = a.handle(get("/api/v1/games/genesis/" + sonic + "/screenshots/1", "K7M29QXA"));
        check(r.status == 200 && r.body == "PIC-screenshot-grid-1", "a screenshot by index");
        check(a.handle(get("/api/v1/games/genesis/" + sonic + "/screenshots/2", "K7M29QXA")).status == 404 && a.handle(get("/api/v1/games/genesis/" + sonic + "/screenshots/x", "K7M29QXA")).status == 400, "no such screenshot: 404; not a number: 400");
        check(a.handle(get("/api/v1/games/genesis/" + api::gameIdOf("/g/SoR-eu.md") + "/art", "K7M29QXA")).status == 404, "a game without a cover: 404");
        check(a.handle(get("/api/v1/games/genesis/gnope00000000/art", "K7M29QXA")).status == 404 && a.handle(get("/api/v1/games/nope/" + sonic + "/art", "K7M29QXA")).status == 404, "unknown game or system: 404");
        check(a.handle(get("/api/v1/games/genesis/" + sonic + "/art", "WRONG123")).status == 401, "art needs the token");
    }
    {   // The games without a cover file.
        api::Request q = get("/api/v1/library/missing-boxart", "K7M29QXA");
        q.query["system"] = "genesis";
        api::Response r = a.handle(q);
        check(r.status == 200 && has(r.body, "Streets of Rage") && !has(r.body, "Sonic The Hedgehog") && has(r.body, "\"total\":1") && has(r.body, "\"gamesChecked\":2"), "missing box art: the games of a system without a cover");
        q.query["system"] = "nowhere";
        check(a.handle(q).status == 404, "missing box art of an unknown system: 404");
        q.query.erase("system");
        r = a.handle(q);
        check(r.status == 200 && has(r.body, "Streets of Rage") && has(r.body, "\"systemsChecked\":"), "missing box art without a system: every visible system");
        q.query["limit"] = "0";
        check(a.handle(q).status == 400, "missing box art: a bad limit is 400");
        api::Request m = get("/mcp", "K7M29QXA");
        m.method = "POST";
        m.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"list_games_missing_boxart\",\"arguments\":{\"system\":\"genesis\"}}}";
        r = a.handle(m);
        check(has(r.body, "Streets of Rage") && has(r.body, "\"isError\":false"), "MCP: list_games_missing_boxart");
    }
    {   // The game by its uid: details with system, pictures, versions; the pictures by number.
        const std::string uid = api::gameUidOf("Genesis", "/g/Sonic.md");
        check(uid == "genesis." + api::gameIdOf("/g/Sonic.md"), "a uid is the system id, a dot and the game id");
        api::Response r = a.handle(get("/api/v1/games/" + uid, "K7M29QXA"));
        check(r.status == 200 && has(r.body, "\"uid\":\"" + uid + "\"") && has(r.body, "\"system\":{\"id\":\"genesis\"") && has(r.body, "\"genre\":\"Platform\"") && has(r.body, "\"format\":\"md\""), "GET /games/{uid}: facts, system and the ROM's file type");
        check(has(r.body, "\"boxart\":\"/api/v1/games/" + uid + "/artworks/boxart\"") && has(r.body, "/artworks/screenshots/1\"") && has(r.body, "/artworks/screenshots/2\"") && !has(r.body, "/artworks/screenshots/3") && has(r.body, "\"screenshotCount\":2"), "the details link the pictures that exist");
        check(!has(r.body, "/g/Sonic"), "no path in the details");
        check(has(r.body, "\"overview\":\"A hedgehog runs.\\nFast.\""), "the details carry the stored description");
        check(!has(a.handle(get("/api/v1/games", "K7M29QXA")).body, "\"overview\"") && !has(a.handle(get("/api/v1/systems/genesis/games", "K7M29QXA")).body, "\"overview\""), "no description in lists");
        r = a.handle(get("/api/v1/games/genesis." + api::gameIdOf("/g/SoR-eu.md"), "K7M29QXA"));
        check(r.status == 200 && has(r.body, "\"boxart\":null") && has(r.body, "\"screenshots\":[]") && has(r.body, "\"USA\""), "a game without pictures says null and an empty list; both discs or ROMs are listed");
        check(!has(r.body, "\"overview\""), "without a stored description the field is left out");
        r = a.handle(get("/api/v1/games/" + uid + "/artworks/boxart", "K7M29QXA"));
        check(r.status == 200 && r.contentType == "image/png" && r.body == "PIC-cover-grid-0", "boxart");
        api::Request q = get("/api/v1/games/" + uid + "/artworks/boxart", "K7M29QXA");
        q.query["size"] = "small";
        check(a.handle(q).body == "PIC-cover-small-0", "boxart size");
        r = a.handle(get("/api/v1/games/" + uid + "/artworks/screenshots/2", "K7M29QXA"));
        check(r.status == 200 && r.body == "PIC-screenshot-grid-1", "screenshot 2 is the second picture");
        check(a.handle(get("/api/v1/games/" + uid + "/artworks/screenshots/3", "K7M29QXA")).status == 404, "a screenshot that does not exist: 404");
        check(a.handle(get("/api/v1/games/" + uid + "/artworks/screenshots/0", "K7M29QXA")).status == 400 && a.handle(get("/api/v1/games/" + uid + "/artworks/screenshots/5", "K7M29QXA")).status == 400, "the number is 1 to 4");
        check(a.handle(get("/api/v1/games/genesis.gnope00000000", "K7M29QXA")).status == 404 && a.handle(get("/api/v1/games/nope.g000000000000", "K7M29QXA")).status == 404 && a.handle(get("/api/v1/games/nodot", "K7M29QXA")).status == 404, "an unknown or malformed uid: 404");
        check(a.handle(get("/api/v1/games/" + uid, "WRONG123")).status == 401 && a.handle(get("/api/v1/games/" + uid + "/artworks/boxart", "WRONG123")).status == 401, "the uid routes need the token");
        q = get("/api/v1/games", "K7M29QXA");
        q.query["q"] = "sonic";
        q.query["system"] = "genesis";
        r = a.handle(q);
        check(has(r.body, "\"uid\":\"" + uid + "\""), "every game in a list carries its uid");
    }
    check(api::systemIdOf("Neo Geo CD") == "neo-geo-cd" && api::systemIdOf("  Atari 2600 (PAL)") == "atari-2600-pal", "a system's id is a slug of its name");
    // The names follow the first region of the order; ids and the catalog's names stay.
    check(api::shownSystemName("Mega Drive") == "Genesis" && api::shownSystemName("NES") == "NES", "the default order is NTSC/U first");
    regions::setOrder("jp,us,eu");
    check(api::shownSystemName("Mega Drive") == "Mega Drive" && api::shownSystemName("SNES") == "Super Famicom", "NTSC/J names");
    regions::setOrder("us,eu,jp");
    check(api::gameIdOf("/g/a") == api::gameIdOf("/g/a") && api::gameIdOf("/g/a") != api::gameIdOf("/g/b") && api::gameIdOf("/g/a").size() == 13, "a game's id is a stable hash of 13 characters");

    api::Response r = a.handle(get("/api/v1/systems"));
    check(r.status == 401, "systems needs the token");
    r = a.handle(getq("/api/v1/systems", {}));
    check(r.status == 200 && has(r.body, "\"id\":\"genesis\"") && has(r.body, "\"id\":\"neo-geo-cd\"") && has(r.body, "\"hidden\":true") && has(r.body, "\"gameCount\":120"), "the systems, hidden ones included");
    check(!has(r.body, "/g/"), "no file path in the answer");
    check(has(r.body, "\"name\":\"NES\",\"names\":{\"eu\":\"NES\",\"us\":\"NES\",\"jp\":\"Famicom\"}"), "a system carries its names of all regions");
    r = a.handle(getq("/api/v1/systems", {{"includeHidden", "false"}}));
    check(!has(r.body, "neo-geo-cd") && has(r.body, "\"genesis\""), "includeHidden=false leaves the hidden system out");
    r = a.handle(getq("/api/v1/systems", {{"includeHidden", "maybe"}}));
    check(r.status == 400 && has(r.body, "invalid_request"), "a bad boolean: 400");

    r = a.handle(getq("/api/v1/systems/genesis", {}));
    check(r.status == 200 && has(r.body, "\"name\":\"Genesis\"") && has(r.body, "\"hasCore\":true"), "one system");
    r = a.handle(getq("/api/v1/systems/nothing", {}));
    check(r.status == 404, "an unknown system: 404");
    r = a.handle(getq("/api/v1/systems/genesis/games", {}));
    check(r.status == 200 && has(r.body, "\"total\":2") && has(r.body, "\"title\":\"Sonic The Hedgehog\"") && has(r.body, "\"versionCount\":2") && !has(r.body, "\"more\""), "the games of a system");
    check(has(r.body, "\"favorite\":true"), "a favorite version makes the game a favorite");
    r = a.handle(getq("/api/v1/systems/nes/games", {{"offset", "100"}, {"limit", "50"}}));
    check(r.status == 200 && has(r.body, "\"total\":120") && has(r.body, "\"offset\":100") && has(r.body, "Sonic Clone 119") && !has(r.body, "Sonic Clone 99\""), "paging: the last 20");
    r = a.handle(getq("/api/v1/systems/nes/games", {{"limit", "500"}}));
    check(r.status == 400, "limit above 200: 400");
    r = a.handle(getq("/api/v1/systems/nes/games", {{"offset", "-1"}}));
    check(r.status == 400, "a negative offset: 400");
    r = a.handle(getq("/api/v1/systems/nes/games", {{"works", "working"}}));
    check(r.status == 400, "works on a system that is not arcade: 400");

    r = a.handle(getq("/api/v1/games", {{"q", "sonic"}}));
    check(r.status == 200 && has(r.body, "\"total\":121") && has(r.body, "\"more\":false") && has(r.body, "\"limit\":50"), "search: every word starts a title word");
    r = a.handle(getq("/api/v1/games", {{"q", "stre rage"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Streets of Rage"), "two terms, both prefixes");
    r = a.handle(getq("/api/v1/games", {{"q", "genesis sonic"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "\"systemName\":\"Genesis\""), "the system name counts as a word");
    r = a.handle(getq("/api/v1/games", {{"q", "metal"}}));
    check(has(r.body, "\"total\":0"), "hidden systems are not searched");
    r = a.handle(getq("/api/v1/games", {{"q", "metal"}, {"system", "neo-geo-cd"}}));
    check(has(r.body, "\"total\":1"), "unless asked for by system");
    r = a.handle(getq("/api/v1/games", {{"q", "sonic"}, {"system", "nope"}}));
    check(r.status == 404, "an unknown system in a search: 404");
    r = a.handle(getq("/api/v1/games", {{"favorite", "true"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Streets of Rage"), "favorites only");
    r = a.handle(getq("/api/v1/games", {{"favorite", "false"}, {"recent", "false"}, {"system", "genesis"}}));
    check(has(r.body, "\"total\":0"), "leave out favorites and recent: nothing is left of Genesis");
    r = a.handle(getq("/api/v1/games", {{"genre", "Platform"}}));
    check(r.status == 200 && has(r.body, "\"total\":1") && has(r.body, "Sonic The Hedgehog") && has(r.body, "\"year\":\"1991\""), "filter by genre; the year shows with the facts");
    r = a.handle(getq("/api/v1/games", {{"players", "2+"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Streets of Rage"), "two or more players");
    r = a.handle(getq("/api/v1/games", {{"players", "1"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Sonic The Hedgehog"), "exactly one player");
    r = a.handle(getq("/api/v1/games", {{"decade", "1990s"}, {"developer", "Sega"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Streets of Rage"), "decade and developer together");
    r = a.handle(getq("/api/v1/games", {{"rating", "4+"}}));
    check(has(r.body, "\"total\":1") && has(r.body, "Sonic The Hedgehog"), "four stars and up; no rating never passes");
    r = a.handle(getq("/api/v1/games", {{"genre", "Platform"}, {"q", "street"}}));
    check(has(r.body, "\"total\":0"), "filters and search narrow together");
    check(a.handle(getq("/api/v1/games", {{"players", "5"}})).status == 400 && a.handle(getq("/api/v1/games", {{"rating", "2+"}})).status == 400 && a.handle(getq("/api/v1/games", {{"decade", "90s"}})).status == 400, "bad filter values: 400");
    r = a.handle(getq("/api/v1/filters/genre", {}));
    check(r.status == 200 && has(r.body, "{\"value\":\"Platform\",\"games\":1}") && has(r.body, "Beat 'em up"), "the genres with counts");
    r = a.handle(getq("/api/v1/filters/players", {}));
    check(has(r.body, "{\"value\":\"1\",\"games\":1}") && has(r.body, "{\"value\":\"2+\",\"games\":1}") && !has(r.body, "3+"), "players values");
    r = a.handle(getq("/api/v1/filters/decade", {{"system", "genesis"}}));
    check(has(r.body, "{\"value\":\"1990s\",\"games\":2}"), "decades");
    r = a.handle(getq("/api/v1/filters/rating", {}));
    check(has(r.body, "{\"value\":\"3+\",\"games\":1}") && has(r.body, "{\"value\":\"4+\",\"games\":1}"), "rating values");
    check(a.handle(getq("/api/v1/filters/colour", {})).status == 404 && a.handle(getq("/api/v1/filters/genre", {{"system", "nope"}})).status == 404, "an unknown field or system: 404");
    r = a.handle(getq("/api/v1/games", {{"limit", "0"}}));
    check(r.status == 400, "limit 0: 400");
    r = a.handle(getq("/api/v1/games", {{"limit", "3"}}));
    check(has(r.body, "\"total\":122") && !has(r.body, "\"more\""), "no query: every visible game, no cap");

    // The cap of 500 matches.
    struct Big : FakeLibrary {
        std::vector<api::LibGame> gamesOf(const std::string &system, bool = false) override {
            std::vector<api::LibGame> many;
            if (system == "Genesis") for (int i = 0; i < 700; ++i) many.push_back({"/g/b" + std::to_string(i), "Sonic Hack " + std::to_string(i), {}, {}});
            return many;
        }
    };
    api::Api big(settings, fake, std::make_shared<Big>());
    big.setConfig(config);
    r = big.handle(getq("/api/v1/games", {{"q", "sonic"}, {"limit", "200"}, {"offset", "400"}}));
    check(has(r.body, "\"total\":500") && has(r.body, "\"more\":true"), "a search finds at most 500 and says there is more");

    // Over all systems the order is by title (or year, rating), and the page is cut after sorting.
    struct Mixed : FakeLibrary {
        std::vector<api::LibGame> gamesOf(const std::string &system, bool withFacts = false) override {
            std::vector<api::LibGame> g;
            if (system == "Genesis") g = {{"/g/b", "bravo", {}, {}}, {"/g/d", "Delta", {}, {}}};
            if (system == "NES") g = {{"/g/a", "Alpha", {}, {}}, {"/g/c", "Charlie", {}, {}}, {"/g/e", "Echo", {}, {}}};
            if (withFacts && system == "Genesis") { g[0].facts = {true, "", "", "", "1993", "", "3.0", "900"}; g[1].facts = {true, "", "", "", "1990", "", "4.5", "900"}; }
            if (withFacts && system == "NES") { g[0].facts = {true, "", "", "", "1993", "", "", ""}; g[1].facts = {true, "", "", "", "1985", "", "4.8", "900"}; }
            return g;
        }
    };
    api::Api mixed(settings, fake, std::make_shared<Mixed>());
    mixed.setConfig(config);
    auto titles = [&](std::map<std::string, std::string> query) {
        const std::string body = mixed.handle(getq("/api/v1/games", std::move(query))).body;
        std::string out;
        const std::string key = "\"title\":\"";
        for (size_t at = body.find(key); at != std::string::npos; at = body.find(key, at + 1))
            out += body.substr(at + key.size(), body.find('"', at + key.size()) - at - key.size()) + " ";
        return out;
    };
    check(titles({}) == "Alpha bravo Charlie Delta Echo ", "title order over all systems, without case");
    check(titles({{"limit", "2"}}) == "Alpha bravo " && titles({{"limit", "2"}, {"offset", "2"}}) == "Charlie Delta " && titles({{"limit", "2"}, {"offset", "4"}}) == "Echo " && titles({{"offset", "9"}}).empty(), "pages are cut after sorting");
    check(titles({{"sort", "year"}}) == "Charlie Delta Alpha bravo Echo ", "sort=year: oldest first, equal years by title, no year last");
    check(titles({{"sort", "rating"}, {"limit", "3"}}) == "Charlie Delta bravo " && titles({{"sort", "rating"}, {"offset", "3"}}) == "Alpha Echo ", "sort=rating: best first, no rating last");
    check(mixed.handle(getq("/api/v1/games", {{"sort", "size"}})).status == 400, "an unknown sort: 400");
    // The cap keeps the first 500 by title, not the first 500 found.
    struct Late : Big {
        std::vector<api::LibGame> gamesOf(const std::string &system, bool withFacts = false) override {
            if (system == "NES") return {{"/g/first", "Sonic 0", {}, {}}};
            return Big::gamesOf(system, withFacts);
        }
    };
    api::Api late(settings, fake, std::make_shared<Late>());
    late.setConfig(config);
    r = late.handle(getq("/api/v1/games", {{"q", "sonic"}, {"limit", "1"}}));
    check(has(r.body, "\"title\":\"Sonic 0\"") && has(r.body, "\"total\":500") && has(r.body, "\"more\":true"), "the cap applies after sorting");

    // A game with its versions.
    const std::string gid = api::gameIdOf("/g/SoR-eu.md");
    r = a.handle(getq("/api/v1/games/genesis/" + gid, {}));
    check(r.status == 200 && has(r.body, "\"versions\":[") && has(r.body, "\"label\":\"Europe\"") && has(r.body, "\"label\":\"USA\"") && has(r.body, "\"sizeBytes\":1024"), "a game with its versions and sizes");
    check(has(r.body, api::versionIdOf("/g/SoR-us.md")) && !has(r.body, "/g/"), "version ids, no paths");
    r = a.handle(getq("/api/v1/games/neo-geo-cd/" + api::gameIdOf("/g/ng/Metal Slug"), {}));
    check(r.status == 200 && !has(r.body, "sizeBytes"), "a disc game has no size");
    r = a.handle(getq("/api/v1/games/genesis/gdeadbeef0000", {}));
    check(r.status == 404, "an unknown game: 404");
    r = a.handle(getq("/api/v1/games/genesis/" + gid + "/launch", {}));
    check(r.status == 405, "launch answers only POST");
    api::Request post = getq("/api/v1/games", {});
    post.method = "POST";
    r = a.handle(post);
    check(r.status == 405, "POST on a library path: 405");


    r = a.handle(getq("/api/v1/library", {}));
    check(r.status == 200 && has(r.body, "\"systems\":3") && has(r.body, "\"games\":123") && has(r.body, "\"files\":124") && has(r.body, "\"systemId\":\"nes\"") && has(r.body, "\"scan\":\"idle\""), "the library overview");
    r = a.handle(getq("/api/v1/games/random", {}));
    check(r.status == 200 && has(r.body, "\"gameId\":\"g") && !has(r.body, "/g/"), "a random game");
    int onlySor = 0;
    for (int i = 0; i < 20; ++i) onlySor += has(a.handle(getq("/api/v1/games/random", {{"favorite", "true"}})).body, "Streets of Rage");
    check(onlySor == 20, "a random favorite is always the favorite");
    r = a.handle(getq("/api/v1/games/random", {{"system", "genesis"}, {"favorite", "false"}}));
    check(r.status == 200, "random with favorite=false still picks");
    r = a.handle(getq("/api/v1/games/random", {{"system", "neo-geo-cd"}, {"favorite", "true"}}));
    check(r.status == 404, "nothing matches: 404");
    r = a.handle(getq("/api/v1/games/random", {{"players", "2+"}}));
    int twoPlayers = 0;
    for (int i = 0; i < 20; ++i) twoPlayers += has(a.handle(getq("/api/v1/games/random", {{"players", "2+"}})).body, "Streets of Rage");
    check(twoPlayers == 20, "a random game by players: only games with that many players");
    r = a.handle(getq("/api/v1/games/random", {{"players", "9"}}));
    check(r.status == 400, "an unknown players value: 400");

    auto postJson = [&](const std::string &body) {
        api::Request q = getq("/api/v1/games/resolve", {});
        q.method = "POST";
        q.body = body;
        return a.handle(q);
    };
    r = postJson("{\"titles\":[\"Sonic the Hedgehog\",\"streets of rage 2\",\"Sonic Clone 7\",\"Nothing Here\"]}");
    check(r.status == 200 && has(r.body, "\"title\":\"Sonic the Hedgehog\",\"matches\":[{") && has(r.body, "Sonic The Hedgehog"), "resolve: a title in other case finds the game");
    check(has(r.body, "\"title\":\"Nothing Here\",\"matches\":[]"), "resolve: no match is an empty list, nothing is invented");
    check(has(r.body, "\"title\":\"streets of rage 2\",\"matches\":[]"), "resolve: a sequel is not the first game");
    r = postJson("{\"titles\":[\"Sonic\"]}");
    check(has(r.body, "Sonic The Hedgehog") && has(r.body, "Sonic Clone 0") && !has(r.body, "Sonic Clone 5\""), "resolve: the word rule, at most 5 matches, exact first");
    check(has(r.body, "\"total\":121") && has(r.body, "\"more\":true"), "resolve: says how many there are beyond the five");
    r = postJson("{\"titles\":[\"Streets of Rage\"],\"system\":\"nes\"}");
    check(has(r.body, "\"matches\":[]"), "resolve: narrowed to one system");
    check(postJson("{\"titles\":[]}").status == 400 && postJson("nonsense").status == 400 && postJson("{}").status == 400, "resolve: a bad body is 400");
    check(postJson("{\"titles\":[\"x\"],\"system\":\"nope\"}").status == 404, "resolve: an unknown system is 404");
    api::Request wrong = getq("/api/v1/games/resolve", {});
    check(a.handle(wrong).status == 405, "resolve answers only POST");
    r = a.handle(getq("/api/v1/library", {}));
    check(has(r.body, "\"gameInfoAvailable\":true") && has(r.body, "\"withFacts\":2") && has(r.body, "\"withRating\":1"), "library coverage of the facts");
    r = a.handle(getq("/api/v1/games/genesis/" + api::gameIdOf("/g/Sonic.md"), {}));
    check(has(r.body, "\"genre\":\"Platform\"") && has(r.body, "\"developer\":\"Sonic Team\"") && has(r.body, "\"rating\":\"4.5\""), "game details carry the facts");

    api::Api bare(settings, fake);
    bare.setConfig(config);
    check(bare.handle(getq("/api/v1/systems", {})).status == 404, "without a library source the path is unknown");
}


void helpChecks() {
    std::printf("-- help\n");
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.help = {{"disc-drive", "Disc drive", "Play discs.", "https://example.org/d.md", "# Disc drive\n\nText.\n"}, {"wifi", "Wi-Fi", "Connect.", "", "# Wi-Fi\n"}};
    api::Api a(settings, std::make_shared<FakeStatus>());
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    check(a.handle(get("/api/v1/help")).status == 401, "help needs the token");
    api::Response r = a.handle(get("/api/v1/help", "K7M29QXA"));
    check(r.status == 200 && has(r.body, "\"id\":\"disc-drive\"") && has(r.body, "\"summary\":\"Play discs.\"") && has(r.body, "\"url\":\"https://example.org/d.md\""), "the topic list");
    check(!has(r.body, "# Disc drive"), "the list carries no guide text");
    r = a.handle(get("/api/v1/help/disc-drive", "K7M29QXA"));
    check(r.status == 200 && has(r.contentType, "text/markdown") && r.body == "# Disc drive\n\nText.\n", "a guide as Markdown");
    check(a.handle(get("/api/v1/help/nothing", "K7M29QXA")).status == 404, "an unknown topic: 404");
    check(a.handle(get("/api/v1/help/disc-drive/x", "K7M29QXA")).status == 404, "a longer path: 404");
}


void mcpChecks() {
    std::printf("-- mcp\n");
    auto lib = std::make_shared<FakeLibrary>();
    api::ApiSettings settings;
    settings.version = "9.9.9";
    settings.hostNames = {"mister"};
    settings.help = {{"disc-drive", "Disc drive", "Play discs.", "", "# Disc drive\n"}};
    api::Api a(settings, std::make_shared<FakeStatus>(), lib, nullptr, std::make_shared<api::MemoryPlaylists>());
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.mcp = true;
    a.setConfig(config);
    auto rpc = [&](const std::string &body, const std::string &token = "K7M29QXA") {
        api::Request q = get("/mcp", token);
        q.method = "POST";
        q.body = body;
        return a.handle(q);
    };
    check(a.handle(get("/mcp", "K7M29QXA")).status == 405, "GET /mcp: 405");
    check(rpc("{}", "").status == 401, "MCP needs the token");
    api::Response r = rpc("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-03-26\"}}");
    check(r.status == 200 && has(r.body, "\"id\":1") && has(r.body, "\"protocolVersion\":\"2025-03-26\"") && has(r.body, "\"instructions\":") && has(r.body, "\"tools\":{"), "initialize negotiates the version and sends instructions");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":\"a\",\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"1999-01-01\"}}");
    check(has(r.body, "\"id\":\"a\"") && has(r.body, "\"protocolVersion\":\"2025-06-18\""), "an unknown version gets the newest we speak");
    r = rpc("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}");
    check(r.status == 202 && r.body.empty(), "a notification: 202, no body");
    check(has(rpc("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}").body, "\"result\":{}"), "ping");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\"}");
    check(has(r.body, "\"name\":\"launch_game\"") && has(r.body, "\"readOnlyHint\":false,\"destructiveHint\":true"), "launching and leaving a game are marked as changing things");
    check(has(r.body, "\"name\":\"search_games\"") && has(r.body, "\"readOnlyHint\":true") && has(r.body, "\"inputSchema\":{\"type\":\"object\""), "tools/list with schemas and hints");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"search_games\",\"arguments\":{\"q\":\"sonic\",\"system\":\"genesis\"}}}");
    check(has(r.body, "\"isError\":false") && has(r.body, "\"structuredContent\":{\"items\"") && has(r.body, "Sonic The Hedgehog") && has(r.body, "\"limit\":25"), "search_games: result, structured content, default limit 25");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"search_games\",\"arguments\":{\"limit\":500}}}");
    check(has(r.body, "\\\"limit\\\":100"), "the limit is held at 100");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"find_games\",\"arguments\":{\"titles\":[\"Sonic the Hedgehog\",\"Nothing Here\"]}}}");
    check(has(r.body, "Sonic The Hedgehog") && has(r.body, "\\\"matches\\\":[]"), "find_games passes the titles");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"get_game\",\"arguments\":{\"systemId\":\"genesis\",\"gameId\":\"" + api::gameIdOf("/g/Sonic.md") + "\"}}}");
    check(has(r.body, "\"isError\":false") && has(r.body, "Platform"), "get_game with path arguments");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"get_game\",\"arguments\":{\"systemId\":\"../x\",\"gameId\":\"g\"}}}");
    check(has(r.body, "\"isError\":true"), "a path argument with a slash is refused");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"get_game\",\"arguments\":{\"systemId\":\"genesis\"}}}");
    check(has(r.body, "\"isError\":true") && has(r.body, "required argument"), "a missing argument is a tool error");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"tools/call\",\"params\":{\"name\":\"get_game\",\"arguments\":{\"systemId\":\"nope\",\"gameId\":\"gx\"}}}");
    check(has(r.body, "\"isError\":true") && has(r.body, "no such system"), "an unknown system is a tool error with the reason");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"tools/call\",\"params\":{\"name\":\"get_help\",\"arguments\":{\"topic\":\"disc-drive\"}}}");
    check(has(r.body, "# Disc drive") && !has(r.body, "structuredContent"), "get_help returns the Markdown as text");
    check(has(rpc("{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"tools/call\",\"params\":{\"name\":\"format_card\"}}").body, "\"code\":-32602"), "an unknown tool: -32602");
    check(has(rpc("{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"nope\"}").body, "\"code\":-32601"), "an unknown method: -32601");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":30,\"method\":\"tools/call\",\"params\":{\"name\":\"create_playlist\",\"arguments\":{\"name\":\"X\"}}}");
    check(has(r.body, "\"isError\":true") && has(r.body, "Allow control"), "a write tool with Allow control off: a tool error that says how to turn it on");
    check(has(rpc("not json").body, "\"code\":-32700"), "broken JSON: -32700");
    check(has(rpc("[1]").body, "\"code\":-32600"), "a batch is not supported: -32600");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"resources/list\"}");
    check(has(r.body, "mister://systems") && has(r.body, "mister://help/disc-drive"), "resources/list");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"resources/read\",\"params\":{\"uri\":\"mister://help/disc-drive\"}}");
    check(has(r.body, "\"mimeType\":\"text/markdown\"") && has(r.body, "# Disc drive"), "resources/read of a guide");
    check(has(rpc("{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"resources/read\",\"params\":{\"uri\":\"file:///etc/passwd\"}}").body, "\"code\":-32002"), "any other URI: not found");
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"prompts/get\",\"params\":{\"name\":\"help-me-with\",\"arguments\":{\"topic\":\"the disc drive\"}}}");
    check(has(r.body, "the disc drive") && has(r.body, "get_help"), "the help prompt carries the topic");
    check(has(rpc("{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"prompts/list\"}").body, "recommend-from-favorites"), "prompts/list");

    api::ApiConfig off = config;
    off.mcp = false;
    a.setConfig(off);
    r = rpc("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}");
    check(r.status == 403 && has(r.body, "mcp_off"), "with MCP switched off: 403 that says how to turn it on");
}


struct FakePlay : api::PlayControl {
    api::LaunchRequest last;
    int launches = 0, menus = 0;
    bool guiShowingSeen = true, runningSeen = false;
    api::PlayOutcome::Kind answer = api::PlayOutcome::Started;
    api::PlayOutcome launch(const api::LaunchRequest &r, bool guiShowing, bool gameRunning) override {
        last = r; ++launches; guiShowingSeen = guiShowing; runningSeen = gameRunning;
        api::PlayOutcome o; o.kind = answer; o.error = "boom"; return o;
    }
    bool returnToMenu(std::string &) override { ++menus; return true; }
};

struct FakeLibraryRecent : FakeLibrary {
    std::string recent;
    std::string recentVersion(const std::string &, const std::string &, const std::vector<std::string> &) override { return recent; }
};

void playChecks() {
    std::printf("-- play\n");
    auto fakeStatus = std::make_shared<FakeStatus>();
    auto lib = std::make_shared<FakeLibraryRecent>();
    auto play = std::make_shared<FakePlay>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    api::Api a(settings, fakeStatus, lib, play);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    auto post = [&](const std::string &path, const std::string &body = std::string()) {
        api::Request q = get(path, "K7M29QXA");
        q.method = "POST";
        q.body = body;
        return a.handle(q);
    };
    const std::string sonic = "/api/v1/games/genesis/" + api::gameIdOf("/g/Sonic.md") + "/launch";
    const std::string rage = "/api/v1/games/genesis/" + api::gameIdOf("/g/SoR-eu.md") + "/launch";

    api::Response r = post(sonic);
    check(r.status == 403 && has(r.body, "forbidden_read_only") && play->launches == 0, "Allow control off: 403, nothing is started");
    config.allowControl = true;
    a.setConfig(config);
    r = post(sonic);
    check(r.status == 202 && has(r.body, "\"started\":true") && !has(r.body, "queued") && play->launches == 1, "a game is started");
    check(play->last.system == "Genesis" && play->last.game == "/g/Sonic.md" && play->last.version == "/g/Sonic.md" && play->last.title == "Sonic The Hedgehog", "the request carries system, file, version and title");
    check(play->guiShowingSeen && !play->runningSeen, "the GUI is on screen: the request goes to it");
    r = post(rage);
    check(r.status == 409 && has(r.body, "needs_version") && has(r.body, "\"label\":\"Europe\"") && has(r.body, "\"label\":\"USA\"") && play->launches == 1, "several versions and no choice: 409 with the list");
    r = post(rage, "{\"versionId\":\"" + api::versionIdOf("/g/SoR-us.md") + "\"}");
    check(r.status == 202 && play->last.version == "/g/SoR-us.md" && has(r.body, api::versionIdOf("/g/SoR-us.md")), "the named version is started");
    r = post(rage, "{\"versionId\":\"vdeadbeef0000\"}");
    check(r.status == 400, "a version the game does not have: 400");
    lib->recent = "/g/SoR-eu.md";
    r = post(rage);
    check(r.status == 202 && play->last.version == "/g/SoR-eu.md", "without a choice the version played last is started");
    r = post("/api/v1/games/genesis/gnope0000000/launch");
    check(r.status == 404, "an unknown game: 404");
    check(post("/api/v1/games/nope/" + api::gameIdOf("/g/Sonic.md") + "/launch").status == 404, "an unknown system: 404");
    api::Request wrongMethod = get(sonic, "K7M29QXA");
    check(a.handle(wrongMethod).status == 405, "GET on launch: 405");

    fakeStatus->snapshot.guiShowing = false;
    fakeStatus->snapshot.coreName = "PSX";
    r = post(sonic);
    check(r.status == 202 && !play->guiShowingSeen && play->runningSeen, "no GUI and a game running: the service is told so");
    play->answer = api::PlayOutcome::Queued;
    r = post(sonic);
    check(r.status == 202 && has(r.body, "\"queued\":true"), "a request waiting for the GUI says queued");
    play->answer = api::PlayOutcome::GuiBusy;
    check(post(sonic).status == 409 && has(post(sonic).body, "gui_busy"), "the GUI did not answer: 409 gui_busy");
    play->answer = api::PlayOutcome::Failed;
    r = post(sonic);
    check(r.status == 502 && has(r.body, "launch_failed") && has(r.body, "boom"), "a failed start: 502 with the reason");
    play->answer = api::PlayOutcome::NeedsVersion;
    check(post(sonic).status == 409, "the GUI asking for a version: 409");

    fakeStatus->snapshot = api::StatusSnapshot();
    fakeStatus->snapshot.kiosk = true;
    r = post(sonic);
    check(r.status == 403 && has(r.body, "kiosk_locked"), "Kiosk mode: 403 kiosk_locked");
    check(post("/api/v1/mister/menu").status == 403, "and the menu call as well");
    fakeStatus->snapshot.kiosk = false;
    fakeStatus->snapshot.discBackupRunning = true;
    check(post(sonic).status == 409 && has(post(sonic).body, "busy"), "a disc backup running: 409 busy");
    fakeStatus->snapshot.discBackupRunning = false;
    r = post("/api/v1/mister/menu");
    check(r.status == 202 && play->menus == 1, "return to menu");
    config.allowControl = false;
    a.setConfig(config);
    check(post("/api/v1/mister/menu").status == 403 && play->menus == 1, "return to menu needs Allow control");

    // The status names the game while its core runs.
    config.allowControl = true;
    a.setConfig(config);
    fakeStatus->snapshot.coreName = "MegaDrive";
    fakeStatus->snapshot.gameSystem = "Genesis";
    fakeStatus->snapshot.gamePath = "/g/SoR-us.md";
    fakeStatus->snapshot.gameTitle = "Streets of Rage";
    r = a.handle(get("/api/v1/status", "K7M29QXA"));
    check(has(r.body, "\"game\":\"Streets of Rage\"") && has(r.body, "\"system\":\"genesis\"") && has(r.body, "\"gameId\":\"" + api::gameIdOf("/g/SoR-us.md") + "\""), "status names the running game");
    fakeStatus->snapshot.coreName = "MENU";
    check(has(a.handle(get("/api/v1/status", "K7M29QXA")).body, "\"system\":null"), "in the menu no game is named");

    // The files between the service and the GUI, and the device's PlayControl.
    const std::string dir = "/tmp/api_test_inbox_" + std::to_string(getpid());
    api::LaunchRequest req;
    req.id = "42"; req.system = "NES"; req.game = "/g/a.nes"; req.version = "/g/b.nes"; req.title = "A\nB"; req.time = long(time(nullptr));
    check(!api::hasLaunchRequest(dir) && api::writeLaunchRequest(dir, req) && api::hasLaunchRequest(dir), "a request is written");
    api::LaunchRequest taken;
    check(api::takeLaunchRequest(dir, taken) && taken.id == "42" && taken.game == "/g/a.nes" && taken.version == "/g/b.nes" && taken.title == "A B", "and taken");
    check(!api::hasLaunchRequest(dir) && !api::takeLaunchRequest(dir, taken), "taking removes it: never started twice");
    req.time -= 500;
    api::writeLaunchRequest(dir, req);
    check(!api::takeLaunchRequest(dir, taken), "an old request is ignored");
    api::DevicePlay device(dir, dir + "/pipe", 600);
    req.time = long(time(nullptr));
    req.id = "43";
    std::thread gui([&] {   // the GUI: takes the request and answers
        for (int i = 0; i < 40; ++i) {
            api::LaunchRequest got;
            if (api::takeLaunchRequest(dir, got)) { api::LaunchResult done; done.kind = api::LaunchResult::Started; api::writeLaunchResult(dir, got.id, done); return; }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    });
    api::PlayOutcome o = device.launch(req, true, false);
    gui.join();
    check(o.kind == api::PlayOutcome::Started, "the device's PlayControl waits for the GUI's answer");
    req.id = "44";
    o = device.launch(req, true, false);
    check(o.kind == api::PlayOutcome::GuiBusy && !api::hasLaunchRequest(dir), "no answer in time: gui busy, and the request is withdrawn");
    req.id = "45";
    o = device.launch(req, false, false);
    check(o.kind == api::PlayOutcome::Queued && api::hasLaunchRequest(dir), "no GUI: the request is kept for it");
    std::string error;
    check(!device.returnToMenu(error) && !error.empty(), "the menu pipe missing: an error with a reason");
    api::clearLaunchFiles(dir);
    rmdir(dir.c_str());
}


void playlistChecks() {
    std::printf("-- playlists\n");
    auto lib = std::make_shared<FakeLibrary>();
    auto store = std::make_shared<api::MemoryPlaylists>();
    store->recent = {{"Genesis", "/g/Sonic.md", "Sonic The Hedgehog"}};
    int signals = 0;
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.onDataChanged = [&] { ++signals; };
    api::Api a(settings, std::make_shared<FakeStatus>(), lib, nullptr, store);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string(), std::map<std::string, std::string> query = {}) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        q.query = std::move(query);
        return a.handle(q);
    };
    const std::string sonic = api::gameIdOf("/g/Sonic.md"), rage = api::gameIdOf("/g/SoR-eu.md"), metal = api::gameIdOf("/g/ng/Metal Slug");
    const std::string ref = "{\"systemId\":\"genesis\",\"gameId\":\"" + sonic + "\"}";

    api::Response r = call("GET", "/api/v1/playlists");
    check(r.status == 200 && has(r.body, "{\"id\":\"favorites\",\"name\":\"Favorites\",\"icon\":\"star\",\"builtIn\":true,\"count\":0}") && has(r.body, "\"id\":\"recent\""), "the built-in lists come first");
    check(call("GET", "/api/v1/playlists/favorites").status == 200 && call("GET", "/api/v1/playlists/nope").status == 404, "a list, an unknown list: 404");

    r = call("PUT", "/api/v1/playlists/favorites/games/genesis/" + sonic);
    check(r.status == 403 && has(r.body, "forbidden_read_only") && store->favorites.empty() && signals == 0, "Allow control off: 403, nothing changed, no signal");
    config.allowControl = true;
    a.setConfig(config);
    r = call("PUT", "/api/v1/playlists/favorites/games/genesis/" + sonic);
    check(r.status == 204 && store->favorites.size() == 1 && signals == 1, "a game becomes a favorite and the GUI is told");
    check(call("PUT", "/api/v1/playlists/favorites/games/genesis/" + sonic).status == 204 && store->favorites.size() == 1 && signals == 1, "again: idempotent, no second signal");
    r = call("GET", "/api/v1/playlists/favorites");
    {   // a favorite on a version other than the game's first file, and the library asked once for two entries of one system
        const auto kept = store->favorites;
        store->favorites.push_back({"Genesis", "/g/SoR-us.md", "Streets of Rage"});
        lib->calls = 0;
        const std::string body = call("GET", "/api/v1/playlists/favorites").body;
        check(body.find("\"favorite\":false") == std::string::npos && body.find("Streets of Rage") != std::string::npos, "a favorite version marks its game");
        check(lib->calls == 1, "one system is asked once for all its entries");
        store->favorites = kept;
    }
    check(has(r.body, "\"total\":1") && has(r.body, "Sonic The Hedgehog") && has(r.body, "\"favorite\":true") && !has(r.body, "/g/"), "the favorites list shows it, no path");
    check(call("PUT", "/api/v1/playlists/recent/games/genesis/" + sonic).status == 409, "Recently played cannot be added to");
    check(call("PUT", "/api/v1/playlists/favorites/games/genesis/gnope0000000").status == 404 && call("PUT", "/api/v1/playlists/favorites/games/nope/" + sonic).status == 404, "an unknown game or system: 404");
    check(call("PUT", "/api/v1/playlists/zzz/games/genesis/" + sonic).status == 404, "an unknown list: 404");

    r = call("POST", "/api/v1/playlists", "{\"name\":\"Shoot 'em ups\",\"icon\":\"rocket\",\"games\":[" + ref + ",{\"systemId\":\"genesis\",\"gameId\":\"" + rage + "\"},{\"systemId\":\"nes\",\"gameId\":\"gnope0000000\"}]}");
    check(r.status == 201 && has(r.body, "\"name\":\"Shoot 'em ups\"") && has(r.body, "\"count\":2") && has(r.body, "\"builtIn\":false"), "create a list with games in one call; an unknown game is skipped");
    const size_t at = r.body.find("\"id\":\"") + 6;
    const std::string id = r.body.substr(at, r.body.find('"', at) - at);
    check(call("POST", "/api/v1/playlists", "{\"name\":\"shoot 'EM ups\"}").status == 409, "the same name in another case: 409");
    check(call("POST", "/api/v1/playlists", "{\"name\":\"Favorites\"}").status == 409 && has(call("POST", "/api/v1/playlists", "{\"name\":\"Favorites\"}").body, "reserved"), "a built-in name: 409 reserved");
    check(call("POST", "/api/v1/playlists", "{\"name\":\"\"}").status == 400 && call("POST", "/api/v1/playlists", "{\"name\":\"" + std::string(33, 'x') + "\"}").status == 400 && call("POST", "/api/v1/playlists", "{}").status == 400 && call("POST", "/api/v1/playlists", "nonsense").status == 400, "bad names and bodies: 400");
    check(call("POST", "/api/v1/playlists", "{\"name\":\"X\",\"icon\":\"No Icon!\"}").status == 400, "a bad icon: 400");

    r = call("GET", "/api/v1/playlists/" + id, "", {{"limit", "1"}});
    check(has(r.body, "\"total\":2") && has(r.body, "\"limit\":1") && has(r.body, "\"icon\":\"rocket\""), "a list pages its games");
    r = call("POST", "/api/v1/playlists/" + id + "/games", "{\"games\":[" + ref + ",{\"systemId\":\"neo-geo-cd\",\"gameId\":\"" + metal + "\"},{\"systemId\":\"genesis\",\"gameId\":\"gnope0000000\"}]}");
    check(r.status == 200 && has(r.body, "\"added\":1") && has(r.body, "\"alreadyIn\":1") && has(r.body, "\"notFound\":[{\"systemId\":\"genesis\",\"gameId\":\"gnope0000000\"}]"), "add many: counts and what was not found");
    check(call("POST", "/api/v1/playlists/" + id + "/games", "{\"games\":[]}").status == 400 && call("POST", "/api/v1/playlists/recent/games", "{\"games\":[" + ref + "]}").status == 409 && call("POST", "/api/v1/playlists/zzz/games", "{\"games\":[" + ref + "]}").status == 404, "empty list 400, Recently played 409, unknown list 404");

    r = call("PATCH", "/api/v1/playlists/" + id, "{\"name\":\"Shmups\",\"icon\":\"controller\"}");
    check(r.status == 200 && has(r.body, "\"name\":\"Shmups\"") && has(r.body, "\"icon\":\"controller\""), "rename and change the icon");
    check(call("PATCH", "/api/v1/playlists/" + id, "{}").status == 400 && call("PATCH", "/api/v1/playlists/favorites", "{\"name\":\"X\"}").status == 409 && call("PATCH", "/api/v1/playlists/zzz", "{\"name\":\"X\"}").status == 404, "empty patch 400, built-in 409, unknown 404");

    r = call("DELETE", "/api/v1/playlists/" + id + "/games/genesis/" + sonic);
    check(r.status == 204 && has(call("GET", "/api/v1/playlists/" + id).body, "\"count\":2") , "take a game out");
    check(call("DELETE", "/api/v1/playlists/" + id + "/games/genesis/" + sonic).status == 204, "again: idempotent");
    check(call("DELETE", "/api/v1/playlists/favorites/games/genesis/" + sonic).status == 204 && store->favorites.empty(), "un-favorite a game");
    const int before = signals;
    check(call("DELETE", "/api/v1/playlists/" + id).status == 204 && store->user.empty() && signals == before + 1, "delete the list, the GUI is told");
    check(call("DELETE", "/api/v1/playlists/favorites").status == 409 && call("DELETE", "/api/v1/playlists/" + id).status == 404, "a built-in list 409, a deleted one 404");
    store->failWrites = 1;
    check(call("POST", "/api/v1/playlists", "{\"name\":\"Y\"}").status == 500, "a failed write: 500 with the reason");
    check(call("PUT", "/api/v1/playlists/favorites/games/genesis/" + sonic).status == 500, "a favorite that cannot be saved: 500");
    check(call("GET", "/api/v1/playlists", "", {}).status == 200 && call("OPTIONS", "/api/v1/playlists").status == 405, "other methods: 405");

    // The refresh signal.
    const std::string dir = "/tmp/api_test_refresh_" + std::to_string(getpid());
    std::string seen;
    check(!api::refreshChanged(dir, seen), "no signal yet");
    api::touchRefresh(dir);
    check(api::refreshChanged(dir, seen) && !api::refreshChanged(dir, seen), "a signal is seen once");
    api::touchRefresh(dir);
    check(api::refreshChanged(dir, seen), "and the next one again");
    unlink((dir + "/refresh").c_str());
    rmdir(dir.c_str());
}

struct FakeFacts : api::MisterFactsSource {
    api::MisterFacts mister() override {
        api::MisterFacts f;
        f.hostname = "mister-test";
        f.mainVersion = "261227";
        f.addresses = {"192.168.1.9"};
        f.uptimeSeconds = 90;
        f.memoryTotal = 1000;
        f.memoryFree = 400;
        f.storage = {{"SD card", 2000, 500}};
        f.facts = {{"Machine", ""}, {"Processor", "ARMv7"}};
        return f;
    }
    api::GuiFeatures features() override {
        api::GuiFeatures g;
        g.theGamesDb = true;
        g.pinnedVersion = "0.10.2";
        return g;
    }
};

void misterChecks() {
    std::printf("-- mister and gui\n");
    auto status = std::make_shared<FakeStatus>();
    auto facts = std::make_shared<FakeFacts>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.version = "0.10.3";
    api::Api a(settings, status, std::make_shared<FakeLibrary>(), nullptr, nullptr);
    a.setFacts(facts);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string()) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        return a.handle(q);
    };
    api::Response r = call("GET", "/api/v1/mister");
    check(r.status == 200 && has(r.body, "\"hostname\":\"mister-test\"") && has(r.body, "\"freeBytes\":400") && has(r.body, "\"name\":\"SD card\"") && has(r.body, "\"label\":\"Processor\"") && has(r.body, "\"mainVersion\":\"261227\""), "GET /mister: facts as data");
    r = call("GET", "/api/v1/gui");
    check(r.status == 200 && has(r.body, "\"version\":\"0.10.3\"") && has(r.body, "\"apiVersion\":\"1\"") && has(r.body, "\"pinnedVersion\":\"0.10.2\"") && has(r.body, "\"theGamesDb\":true") && has(r.body, "\"gameInfoAvailable\""), "GET /gui: version, library, features");
    check(call("POST", "/api/v1/mister").status == 405, "wrong methods: 405");
    config.allowControl = true;
    a.setConfig(config);
    check(call("POST", "/api/v1/mister/reboot", "{\"confirm\":true}").status == 404, "there is no reboot over the API");
    api::Request q = get("/api/v1/mister", "WRONG123");
    check(a.handle(q).status == 401, "no token: 401");
}

struct FakeGui : api::GuiLink {
    bool answers = true;
    std::string lastOp, lastArgs;
    bool call(const std::string &op, const std::string &args, int, int &status, std::string &body) override {
        lastOp = op;
        lastArgs = args;
        if (!answers) return false;
        status = 200;
        body = "{\"phase\":\"ready\",\"earned\":1,\"total\":2,\"items\":[]}";
        return true;
    }
};

struct ArcadeLibrary : FakeLibrary {
    std::vector<api::LibSystem> systems() override {
        std::vector<api::LibSystem> s = FakeLibrary::systems();
        s.push_back({"Arcade", "Arcade", false, 3, true, true});
        return s;
    }
    std::vector<api::LibGame> gamesOf(const std::string &system, bool withFacts = false) override {
        if (system == "Arcade") return {{"/a/Alpha.mra", "Alpha", {}, {}}, {"/a/Beta.mra", "Beta", {}, {}}, {"/a/Gamma.mra", "Gamma", {}, {}}};
        return FakeLibrary::gamesOf(system, withFacts);
    }
};

struct VerdictGui : api::GuiLink {
    bool available = true;
    bool call(const std::string &op, const std::string &, int, int &status, std::string &body) override {
        if (op != "arcade.verdicts") return false;
        status = 200;
        body = available ? "{\"available\":true,\"working\":[\"/a/Alpha.mra\"],\"broken\":[\"/a/Beta.mra\"]}" : "{\"available\":false,\"working\":[],\"broken\":[]}";
        return true;
    }
};

void arcadeAndPlaylistRandomChecks() {
    std::printf("-- arcade works filter, random from a playlist\n");
    auto status = std::make_shared<FakeStatus>();
    status->snapshot.guiShowing = true;
    auto gui = std::make_shared<VerdictGui>();
    auto store = std::make_shared<api::MemoryPlaylists>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    api::Api a(settings, status, std::make_shared<ArcadeLibrary>(), nullptr, store);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    auto list = [&](const char *works) {
        api::Request q = get("/api/v1/systems/arcade/games", "K7M29QXA");
        if (works) q.query["works"] = works;
        return a.handle(q);
    };
    check(list("working").status == 404, "works without a link to the GUI: 404");
    a.setGui(gui);
    api::Response r = list("working");
    check(r.status == 200 && has(r.body, "\"total\":1") && has(r.body, "Alpha") && !has(r.body, "Beta") && !has(r.body, "Gamma"), "works=working: the games that might work");
    r = list("broken");
    check(r.status == 200 && has(r.body, "\"total\":1") && has(r.body, "Beta") && !has(r.body, "Alpha"), "works=broken: only what the check found wanting (Gamma was never seen)");
    r = list("all");
    check(r.status == 200 && has(r.body, "\"total\":3"), "works=all: everything");
    r = list("maybe");
    check(r.status == 400, "an unknown works value: 400");
    gui->available = false;
    r = list("working");
    check(r.status == 409 && has(r.body, "arcade_check_missing"), "no check yet: 409 that says so");
    r = list(nullptr);
    check(r.status == 200 && has(r.body, "\"total\":3"), "no works parameter needs no check");

    gui->available = true;
    config.mcp = true;
    a.setConfig(config);
    {
        api::Request q = get("/mcp", "K7M29QXA");
        q.method = "POST";
        q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"list_system_games\",\"arguments\":{\"systemId\":\"arcade\",\"works\":\"working\"}}}";
        api::Response m = a.handle(q);
        check(m.status == 200 && has(m.body, "Alpha") && !has(m.body, "Beta"), "MCP list_system_games with works");
        q.body = "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"random_game\",\"arguments\":{\"players\":\"2+\"}}}";
        m = a.handle(q);
        check(m.status == 200 && has(m.body, "Streets of Rage"), "MCP random_game by players");
    }

    std::string id;
    store->create("Mine", "star", id);
    bool was = false;
    store->add(id, {"Arcade", "/a/Gamma.mra", "Gamma"}, was);
    int onlyGamma = 0;
    for (int i = 0; i < 10; ++i) {
        api::Request q = get("/api/v1/games/random", "K7M29QXA");
        q.query["playlist"] = id;
        onlyGamma += has(a.handle(q).body, "Gamma");
    }
    check(onlyGamma == 10, "random from a playlist: only its games");
    api::Request q = get("/api/v1/games/random", "K7M29QXA");
    q.query["playlist"] = "nope";
    check(a.handle(q).status == 404, "random from an unknown playlist: 404");
}

std::string readAll(const std::string &path);
void writeAll(const std::string &path, const std::string &text);

void iniChecks() {
    std::printf("-- MiSTer.ini and the MiSTer settings\n");
    char templ[] = "/tmp/api-ini-XXXXXX";
    const std::string root = mkdtemp(templ);
    api::FileIniPaths paths;
    paths.ini = root + "/MiSTer.ini";
    paths.example = root + "/MiSTer_example.ini";
    paths.backupDir = root + "/backups";
    paths.guard.ini = paths.ini;
    paths.guard.marker = root + "/ini-pending";
    paths.guard.before = root + "/ini-before.ini";
    paths.guard.revertedNote = root + "/ini-reverted";
    double uptime = 1000;
    IniGuard::Clock clock;
    clock.bootId = [] { return std::string("boot-1"); };
    clock.uptime = [&uptime] { return uptime; };
    auto ini = std::make_shared<api::FileIni>(paths, clock, [] { return std::vector<std::string>{"SNES", "Genesis"}; });
    const std::string base = "[MiSTer]\nmain=mister-pat/MiSTer_gui\ngui=mister-pat/mister-gui\nvideo_mode=8\n\n[Saturn]\nvsync_adjust=0\n";
    writeAll(paths.ini, base);
    writeAll(paths.example, "[MiSTer]\n;video_mode=8\n;vsync_adjust=0\n;vscale_mode=0\n");

    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    auto status = std::make_shared<FakeStatus>();
    api::Api a(settings, status, std::make_shared<FakeLibrary>());
    a.setIni(ini);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.allowControl = false;
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string(), const std::map<std::string, std::string> &query = {}) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        for (const auto &kv : query) q.query[kv.first] = kv.second;
        return a.handle(q);
    };
    auto field = [](const std::string &json, const std::string &key) {
        JsonValue v;
        std::string e;
        parseJson(json, v, e);
        return v[key].isString() ? v[key].asString() : std::string();
    };

    api::Response r = call("GET", "/api/v1/mister/ini");
    check(r.status == 200 && has(r.body, "video_mode=8") && has(r.body, "\"sections\":[\"MiSTer\",\"Saturn\"]") && has(r.body, "\"state\":\"none\""), "GET /mister/ini: the text, the sections, nothing pending");
    const std::string hash = field(r.body, "sha256");
    check(hash.size() == 64, "GET /mister/ini: a sha256");
    check(call("PUT", "/api/v1/mister/ini", "{\"content\":\"x\"}").status == 403, "PUT /mister/ini without Allow control: 403");
    check(call("PATCH", "/api/v1/mister/settings", "{\"changes\":[{\"key\":\"video_mode\",\"value\":\"9\"}]}").status == 403, "PATCH /mister/settings without Allow control: 403");
    check(call("GET", "/api/v1/mister/settings").status == 200, "reading the settings needs no Allow control");
    config.allowControl = true;
    a.setConfig(config);

    // PUT: the whole file
    const std::string edited = "[MiSTer]\nmain=mister-pat/MiSTer_gui\ngui=mister-pat/mister-gui\nvideo_mode=9\n\n[Saturn]\nvsync_adjust=0\n";
    r = call("PUT", "/api/v1/mister/ini", "{\"expectedSha256\":\"" + std::string(64, '0') + "\",\"content\":" + api::JsonWriter().value(edited).str() + "}");
    check(r.status == 409 && has(r.body, "conflict") && readAll(paths.ini) == base, "PUT with an outdated sha256: 409, the file is as it was");
    r = call("PUT", "/api/v1/mister/ini", "{\"expectedSha256\":\"" + hash + "\",\"content\":" + api::JsonWriter().value(edited).str() + "}");
    check(r.status == 200 && has(r.body, "\"changed\":true") && has(r.body, "\"restartRequired\":true") && has(r.body, "savedNotRestarted") && readAll(paths.ini) == edited, "PUT: written, a restart is needed, the change waits for the user");
    check(readAll(paths.guard.before) == base, "PUT: the old file is kept for the undo");
    DIR *d = opendir(paths.backupDir.c_str());
    int backups = 0;
    while (d) { dirent *e = readdir(d); if (!e) break; if (e->d_name[0] != '.') ++backups; }
    if (d) closedir(d);
    check(backups == 1, "PUT: one backup of the old file");
    {   // putting the file back as it was leaves nothing to keep or undo
        const std::string current = readAll(paths.ini);
        check(call("PUT", "/api/v1/mister/ini", "{\"content\":" + api::JsonWriter().value(base).str() + "}").status == 200 && readAll(paths.ini) == base, "PUT: the original text goes back");
        check(has(call("GET", "/api/v1/mister/ini").body, "\"state\":\"none\"") && access(paths.guard.before.c_str(), F_OK) != 0, "PUT back to the confirmed file: nothing pending, the kept copy is gone");
        call("PUT", "/api/v1/mister/ini", "{\"content\":" + api::JsonWriter().value(current).str() + "}");   // forward again for the next steps
    }
    r = call("PUT", "/api/v1/mister/ini", "{\"content\":\"[MiSTer]\\nmain=other\\ngui=mister-pat/mister-gui\\n\"}");
    check(r.status == 409 && has(r.body, "main and gui") && readAll(paths.ini) == edited, "PUT with another main: refused, file untouched");
    check(call("PUT", "/api/v1/mister/ini", "[]").status == 400, "PUT with a body that is not the expected object: 400");

    // GET /mister/settings
    r = call("GET", "/api/v1/mister/settings");
    check(r.status == 200 && has(r.body, "\"scope\":\"global\"") && has(r.body, "\"key\":\"video_mode\"") && has(r.body, "\"name\":\"Video output and scaling\""), "GET /mister/settings: groups and items with their explanations");
    {
        JsonValue v;
        std::string e;
        parseJson(r.body, v, e);
        bool found = false, vscaleDefault = false;
        for (const JsonValue &i : v["items"].items) {
            if (i["key"].asString() == "video_mode") found = i["state"].asString() == "set" && i["value"].asString() == "9";
            if (i["key"].asString() == "vscale_mode") vscaleDefault = i["state"].asString() == "default" && i["value"].type == JsonValue::Type::Null;
        }
        check(found && vscaleDefault, "GET /mister/settings: the current value, 'set' or 'default'");
        bool genesis = false;
        for (const JsonValue &s : v["sections"].items) genesis = genesis || s["name"].asString() == "Genesis";
        check(genesis && has(r.body, "\"name\":\"arcade_vertical\"") && has(r.body, "\"name\":\"Saturn\""), "GET /mister/settings: the core sections (installed cores, arcade, those in the file)");
    }
    r = call("GET", "/api/v1/mister/settings", "", {{"section", "Saturn"}});
    check(r.status == 200 && has(r.body, "\"scope\":\"core\"") && has(r.body, "\"inFile\":true") && has(r.body, "\"globalValue\"") && !has(r.body, "\"key\":\"bt_auto_disconnect\""), "GET with a section: that core's values next to the global ones, only the groups that make sense per core");

    // PATCH
    const std::string before = readAll(paths.ini);
    auto patch = [&](const std::string &body) { return call("PATCH", "/api/v1/mister/settings", body); };
    r = patch("{\"changes\":[{\"key\":\"video_info\",\"value\":\"11\"}]}");
    check(r.status == 400 && has(r.body, "from 0 to 10") && readAll(paths.ini) == before, "a number above its range: 400 with the range");
    check(patch("{\"changes\":[{\"key\":\"video_info\",\"value\":\"abc\"}]}").status == 400 && patch("{\"changes\":[{\"key\":\"video_info\",\"value\":\"-1\"}]}").status == 400, "a number that is not a number, or below the range: 400");
    check(patch("{\"changes\":[{\"key\":\"video_info\",\"value\":\"5 ; x\"}]}").status == 400, "a value with a comment sign: 400");
    r = patch("{\"changes\":[{\"key\":\"vscale_mode\",\"value\":\"banana\"}]}");
    check(r.status == 400 && readAll(paths.ini) == before, "a value outside the choices: 400, nothing written");
    r = patch("{\"changes\":[{\"key\":\"main\",\"value\":\"x\"}]}");
    check(r.status == 400 && has(r.body, "PUT /mister/ini") && readAll(paths.ini) == before, "main is not a setting of this API: 400");
    r = patch("{\"changes\":[{\"key\":\"vscale_mode\",\"value\":\"1\"},{\"key\":\"not_a_setting\",\"value\":\"1\"}]}");
    check(r.status == 400 && readAll(paths.ini) == before, "one bad change in a list: none is written");
    r = patch("{\"changes\":[{\"key\":\"vscale_mode\",\"value\":\"1\"},{\"key\":\"video_mode\",\"unset\":true}]}");
    check(r.status == 200 && has(r.body, "\"applied\":2") && has(r.body, "\"changed\":true"), "PATCH: applied");
    const std::string now = readAll(paths.ini);
    check(has(now, "vscale_mode=1") && has(now, ";video_mode=9") && has(now, "[Saturn]\nvsync_adjust=0"), "PATCH: the line is set, the other is commented out, the Saturn section is as it was");
    check(readAll(paths.guard.before) == base, "PATCH: the undo still goes back to what was there at the first change of this boot");
    r = patch("{\"section\":\"Genesis\",\"changes\":[{\"key\":\"vsync_adjust\",\"value\":\"1\"}]}");
    check(r.status == 200 && has(readAll(paths.ini), "[Genesis]\nvsync_adjust=1"), "PATCH in the body's section: a new core section is added");
    r = patch("{\"section\":\"Genesis\",\"changes\":[{\"key\":\"bt_auto_disconnect\",\"value\":\"1\"}]}");
    check(r.status == 400 && has(r.body, "every core"), "a global-only setting for a core: 400");
    r = patch("{\"changes\":[{\"key\":\"vscale_mode\",\"value\":\"1\"}]}");
    check(r.status == 200 && has(r.body, "\"changed\":false") && has(r.body, "\"restartRequired\":false"), "the same value again: nothing changes, no restart");
    status->snapshot.kiosk = true;
    check(patch("{\"changes\":[{\"key\":\"vscale_mode\",\"value\":\"0\"}]}").status == 403, "PATCH in Kiosk mode: 403");
    status->snapshot.kiosk = false;
    {   // the same through MCP
        config.mcp = true;
        a.setConfig(config);
        auto rpc = [&](const std::string &name, const std::string &arguments) {
            api::Request q = get("/mcp", "K7M29QXA");
            q.method = "POST";
            q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}}";
            return a.handle(q);
        };
        r = rpc("get_mister_settings", "{\"section\":\"Saturn\"}");
        check(r.status == 200 && has(r.body, "globalValue") && !has(r.body, "isError\":true"), "MCP get_mister_settings with a section");
        r = rpc("update_mister_settings", "{\"changes\":[{\"key\":\"video_info\",\"value\":\"4\"}]}");
        check(r.status == 200 && has(readAll(paths.ini), "video_info=4") && !has(r.body, "isError\":true"), "MCP update_mister_settings writes");
        std::string text, readError;
        ini->read(text, readError);
        r = rpc("set_mister_ini", "{\"expectedSha256\":\"" + std::string(64, '1') + "\",\"content\":" + api::JsonWriter().value(text).str() + "}");
        check(has(r.body, "changed since you read it") && has(r.body, "isError\":true"), "MCP set_mister_ini with a stale hash is a tool error");
        r = rpc("get_mister_ini", "{}");
        check(r.status == 200 && has(r.body, "video_info=4"), "MCP get_mister_ini");
    }
    uptime = 1050;   // a restart later the 30 seconds run
    check(call("GET", "/api/v1/mister/ini").status == 200, "reading is always possible");

    std::string cmd = "rm -rf " + root;
    if (std::system(cmd.c_str()) != 0) std::printf("(scratch files stay in %s)\n", root.c_str());
}

// GET /disc with what the card holds for the inserted disc, and its pictures.
void discChecks() {
    std::printf("-- disc artwork\n");
    struct DiscGui : api::GuiLink {
        std::string reply = "{\"media\":\"readable\",\"console\":\"saturn\",\"title\":\"DISCWORLD\",\"coreReady\":true,\"artworkId\":\"saturn-T-1\"}";
        bool call(const std::string &op, const std::string &, int, int &status, std::string &body) override {
            status = 200;
            body = reply;
            return op == "disc.get";
        }
    };
    char templ[] = "/tmp/mister-disc-XXXXXX";
    const std::string root = mkdtemp(templ);
    auto status = std::make_shared<FakeStatus>();
    auto gui = std::make_shared<DiscGui>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.discCacheDir = root;
    api::Api a(settings, status, std::make_shared<FakeLibrary>());
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    a.setGui(gui);
    auto call = [&](const std::string &path) { return a.handle(get(path, "K7M29QXA")); };

    api::Response r = call("/api/v1/disc");
    check(r.status == 200 && has(r.body, "\"title\":\"DISCWORLD\"") && has(r.body, "\"artworkState\":\"notLookedUp\"") && has(r.body, "\"screenshotCount\":0") && has(r.body, "\"boxart\":null") && !has(r.body, "\"year\""), "nothing stored: the drive's state, notLookedUp");
    check(call("/api/v1/disc/artworks/boxart").status == 404 && call("/api/v1/disc/artworks/screenshots/1").status == 404, "nothing stored: no pictures");

    const std::string dir = root + "/saturn-T-1";
    mkdir(dir.c_str(), 0755);
    writeAll(dir + "/metadata.json", "{\"release_year\":\"1996\",\"thegamesdb_game_id\":\"42\"}");
    r = call("/api/v1/disc");
    check(has(r.body, "\"artworkState\":\"ready\"") && has(r.body, "\"year\":\"1996\"") && !has(r.body, "\"players\""), "a year only: ready, other fields left out");
    writeAll(dir + "/metadata.json", "{}");
    check(has(call("/api/v1/disc").body, "\"artworkState\":\"missing\""), "looked up, nothing found: missing");

    writeAll(dir + "/metadata.json", "{\"release_year\":\"1996\",\"thegamesdb_game_id\":\"42\"}");
    writeAll(dir + "/thegamesdb-details.json", "{\"game_id\":\"42\",\"players\":\"1\",\"coop\":\"No\",\"rating\":\"T - Teen\",\"overview\":\"A wizard.\"}");
    writeAll(dir + "/boxart.jpg", "COVER");
    writeAll(dir + "/screenshot-1.jpg", "SHOT1");
    writeAll(dir + "/screenshot-3.jpg", "SHOT3");
    r = call("/api/v1/disc");
    check(has(r.body, "\"players\":\"1\"") && has(r.body, "\"coop\":\"No\"") && has(r.body, "\"rating\":\"T - Teen\"") && has(r.body, "\"overview\":\"A wizard.\"") && has(r.body, "\"screenshotCount\":2") && has(r.body, "/api/v1/disc/artworks/boxart?disc=saturn-T-1&v="), "stored data: the fields and picture links");

    r = call("/api/v1/disc/artworks/boxart");
    check(r.status == 200 && r.contentType == "image/jpeg" && r.body == "COVER", "the cover");
    check(call("/api/v1/disc/artworks/screenshots/2").body == "SHOT3" && call("/api/v1/disc/artworks/screenshots/3").status == 404, "n counts the pictures there are");
    check(call("/api/v1/disc/artworks/screenshots/0").status == 400, "n starts at 1");
    api::Request sized = get("/api/v1/disc/artworks/boxart", "K7M29QXA");
    sized.query["size"] = "huge";
    check(a.handle(sized).status == 400, "an unknown size: 400");
    std::string tag;
    for (const auto &h : r.headers) if (h.first == "ETag") tag = h.second;
    api::Request again = get("/api/v1/disc/artworks/boxart", "K7M29QXA");
    again.ifNoneMatch = tag;
    check(!tag.empty() && a.handle(again).status == 304, "the same disc: 304");
    gui->reply = "{\"media\":\"readable\",\"artworkId\":\"saturn-T-2\"}";
    check(a.handle(again).status == 404, "another disc: the old tag does not answer for it");

    gui->reply = "{\"media\":\"readable\",\"artworkId\":\"saturn-T-2\",\"artworkState\":\"searching\"}";
    check(has(call("/api/v1/disc").body, "\"artworkState\":\"searching\""), "a lookup under way");
    gui->reply = "{\"media\":\"noDisc\"}";
    r = call("/api/v1/disc");
    check(r.status == 200 && !has(r.body, "artwork") && !has(r.body, "screenshotCount"), "no disc: no artwork fields");
    gui->reply = "{\"media\":\"readable\",\"artworkId\":\"../saturn-T-1\"}";
    check(call("/api/v1/disc/artworks/boxart").status == 404, "an id that leaves the folder is not read");
    status->snapshot.guiShowing = false;
    check(call("/api/v1/disc").status == 409 && call("/api/v1/disc/artworks/boxart").status == 409, "a game runs: gui_not_showing");
}

void guiCallChecks() {
    std::printf("-- gui calls\n");
    auto status = std::make_shared<FakeStatus>();
    auto gui = std::make_shared<FakeGui>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    api::Api a(settings, status, std::make_shared<FakeLibrary>());
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    const std::string sonic = api::gameIdOf("/g/Sonic.md"), rage = api::gameIdOf("/g/SoR-eu.md");
    const std::string path = "/api/v1/games/genesis/" + sonic + "/achievements";
    check(a.handle(get(path, "K7M29QXA")).status == 404, "no link to the GUI: 404");
    a.setGui(gui);
    api::Response r = a.handle(get(path, "K7M29QXA"));
    check(r.status == 200 && has(r.body, "\"phase\":\"ready\"") && gui->lastOp == "achievements" && has(gui->lastArgs, "\"system\":\"Genesis\"") && has(gui->lastArgs, "/g/Sonic.md"), "the GUI's answer is passed on, with the game's path");
    api::Request q = get("/api/v1/games/genesis/" + rage + "/achievements", "K7M29QXA");
    q.query["versionId"] = api::versionIdOf("/g/SoR-us.md");
    a.handle(q);
    check(has(gui->lastArgs, "\"version\":\"/g/SoR-us.md\""), "a version id becomes that version's file");
    q.query["versionId"] = "vnope00000000";
    check(a.handle(q).status == 404, "an unknown version: 404");
    check(a.handle(get("/api/v1/games/genesis/gnope00000000/achievements", "K7M29QXA")).status == 404, "an unknown game: 404");
    gui->answers = false;
    r = a.handle(get(path, "K7M29QXA"));
    check(r.status == 409 && has(r.body, "gui_busy"), "no answer in time: 409 gui_busy");
    status->snapshot.guiShowing = false;
    gui->lastOp.clear();
    r = a.handle(get(path, "K7M29QXA"));
    check(r.status == 409 && has(r.body, "gui_not_showing") && gui->lastOp.empty(), "a game running: 409 gui_not_showing, the GUI is not asked");
    check(a.handle(get(path, "WRONG123")).status == 401, "needs the token");
    {   // a game runs: the service looks the set up itself
        struct FakeAchievements : api::AchievementSource {
            api::RaRom rom;
            bool refresh = false;
            std::string answer(const api::RaRom &r, bool again) override { rom = r; refresh = again; return "{\"phase\":\"searching\"}"; }
        };
        auto own = std::make_shared<FakeAchievements>();
        api::ApiSettings withOwn = settings;
        withOwn.achievements = own;
        api::Api b(withOwn, status, std::make_shared<FakeLibrary>());
        b.setConfig(config);
        b.setGui(gui);
        r = b.handle(get(path, "K7M29QXA"));
        check(r.status == 200 && has(r.body, "searching") && own->rom.file == "/g/Sonic.md" && !own->refresh && gui->lastOp.empty(), "a game running: the service answers, the GUI is not asked");
        api::Request again = get(path, "K7M29QXA");
        again.method = "POST";
        check(b.handle(again).status == 202 && own->refresh, "POST asks RetroAchievements again: 202");
        again.method = "DELETE";
        check(b.handle(again).status == 405, "other methods: 405");
        status->snapshot.guiShowing = true;
        gui->answers = true;
        again.method = "POST";
        check(b.handle(again).status == 202 && gui->lastOp == "achievements" && has(gui->lastArgs, "\"refresh\":true"), "POST with the GUI on screen: the GUI refreshes");
        status->snapshot.guiShowing = false;
        gui->answers = false;
        gui->lastOp.clear();
    }

    // The profile.
    gui->lastOp.clear();
    status->snapshot.guiShowing = true;
    gui->answers = true;
    check(a.handle(get("/api/v1/profile", "K7M29QXA")).status == 200 && gui->lastOp == "profile", "GET /profile asks the GUI");
    api::Request post = get("/api/v1/profile", "K7M29QXA");
    post.method = "POST";
    check(a.handle(post).status == 405 && a.handle(get("/api/v1/profile", "WRONG123")).status == 401, "only GET, and only with the token");

    // Settings go through the GUI as well.
    status->snapshot.guiShowing = true;
    gui->answers = true;
    r = a.handle(get("/api/v1/gui/settings", "K7M29QXA"));
    check(r.status == 200 && gui->lastOp == "settings.get", "GET /gui/settings asks the GUI");
    auto patch = [&](const std::string &body) { api::Request p = get("/api/v1/gui/settings", "K7M29QXA"); p.method = "PATCH"; p.body = body; return a.handle(p); };
    gui->lastOp.clear();
    check(patch("{\"startTab\":\"games\"}").status == 403 && gui->lastOp.empty(), "PATCH with Allow control off: 403, the GUI is not asked");
    config.allowControl = true;
    a.setConfig(config);
    status->snapshot.kiosk = true;
    check(patch("{\"startTab\":\"games\"}").status == 403 && gui->lastOp.empty(), "PATCH in Kiosk mode: 403");
    status->snapshot.kiosk = false;
    r = patch("{\"startTab\":\"games\"}");
    check(r.status == 200 && gui->lastOp == "settings.patch" && gui->lastArgs == "{\"startTab\":\"games\"}", "PATCH passes the body to the GUI");
    check(patch("").status == 400 && patch(std::string(5000, ' ')).status == 400, "an empty or huge body: 400");
    auto folders = [&](const std::string &method, const std::string &body) {
        api::Request p = get("/api/v1/library/folders", "K7M29QXA"); p.method = method; p.body = body; return a.handle(p); };
    check(folders("GET", "").status == 200 && gui->lastOp == "folders.get", "GET /library/folders asks the GUI");
    r = folders("PUT", "{\"mergeSameSystem\":true}");
    check(r.status == 200 && gui->lastOp == "folders.put" && gui->lastArgs == "{\"mergeSameSystem\":true}", "PUT /library/folders passes the body on");
    check(folders("PUT", "").status == 400 && folders("DELETE", "").status == 405, "folders: no body 400, other methods 405");
    api::Request wrong = get("/api/v1/gui/settings", "K7M29QXA");
    wrong.method = "DELETE";
    check(a.handle(wrong).status == 405, "other methods: 405");

    // Credentials: only the GUI sees a secret; the service forwards, never reads back.
    config.allowControl = false;
    a.setConfig(config);
    gui->answers = true;
    status->snapshot.guiShowing = true;
    auto cred = [&](const std::string &method, const std::string &path, const std::string &body = std::string()) { api::Request q = get(path, "K7M29QXA"); q.method = method; q.body = body; return a.handle(q); };
    gui->lastOp.clear();
    check(cred("GET", "/api/v1/gui/credentials").status == 403 && gui->lastOp.empty(), "listing the keys needs Allow control too");
    config.allowControl = true;
    a.setConfig(config);
    check(cred("GET", "/api/v1/gui/credentials").status == 200 && gui->lastOp == "credentials.list", "list: asks the GUI");
    check(cred("PUT", "/api/v1/gui/credentials/nope", "{\"values\":{\"apiKey\":\"x\"}}").status == 404, "an unknown service: 404");
    check(cred("PUT", "/api/v1/gui/credentials/thegamesdb", "{}").status == 400 && cred("PUT", "/api/v1/gui/credentials/thegamesdb", "{\"values\":\"x\"}").status == 400 && cred("PUT", "/api/v1/gui/credentials/thegamesdb", "junk").status == 400, "a body without values: 400");
    gui->lastOp.clear();
    r = cred("PUT", "/api/v1/gui/credentials/thegamesdb", "{\"values\":{\"apiKey\":\"SECRET-KEY-1\"}}");
    check(r.status == 200 && gui->lastOp == "credentials.put" && has(gui->lastArgs, "\"provider\":\"thegamesdb\"") && has(gui->lastArgs, "SECRET-KEY-1") && !has(r.body, "SECRET"), "a key goes to the GUI as it is; the answer has none");
    check(cred("DELETE", "/api/v1/gui/credentials/screenscraper").status == 200 && gui->lastOp == "credentials.delete", "DELETE asks the GUI");
    check(cred("POST", "/api/v1/gui/credentials/screenscraper/check").status == 200 && gui->lastOp == "credentials.checkstart", "POST check");
    check(cred("GET", "/api/v1/gui/credentials/screenscraper/check").status == 200 && gui->lastOp == "credentials.check", "GET check");
    check(cred("PATCH", "/api/v1/gui/credentials/screenscraper").status == 405 && cred("PUT", "/api/v1/gui/credentials").status == 405 && cred("GET", "/api/v1/gui/credentials/screenscraper/x").status == 404, "wrong methods and paths");
    status->snapshot.kiosk = true;
    gui->lastOp.clear();
    check(cred("PUT", "/api/v1/gui/credentials/thegamesdb", "{\"values\":{\"apiKey\":\"k\"}}").status == 403 && cred("DELETE", "/api/v1/gui/credentials/thegamesdb").status == 403 && gui->lastOp.empty(), "Kiosk mode: writes refused");
    check(cred("GET", "/api/v1/gui/credentials/thegamesdb/check").status == 200, "Kiosk mode: reading the check result is fine");
    status->snapshot.kiosk = false;

    // The update.
    status->snapshot.discBackupRunning = false;
    gui->lastOp.clear();
    check(cred("GET", "/api/v1/gui/update").status == 200 && gui->lastOp == "update.get", "GET /gui/update asks the GUI, no Allow control needed");
    config.allowControl = false;
    a.setConfig(config);
    check(cred("POST", "/api/v1/gui/update/check").status == 403 && cred("POST", "/api/v1/gui/update/install").status == 403 && cred("DELETE", "/api/v1/gui/update").status == 403, "check, install and cancel need Allow control");
    config.allowControl = true;
    a.setConfig(config);
    check(cred("POST", "/api/v1/gui/update/check").status == 200 && gui->lastOp == "update.check", "POST check");
    status->snapshot.kiosk = true;
    gui->lastOp.clear();
    check(cred("POST", "/api/v1/gui/update/install").status == 403 && gui->lastOp.empty(), "Kiosk mode refuses the install");
    check(cred("POST", "/api/v1/gui/update/check").status == 200, "the check is fine in Kiosk mode");
    status->snapshot.kiosk = false;
    status->snapshot.discBackupRunning = true;
    gui->lastOp.clear();
    r = cred("POST", "/api/v1/gui/update/install");
    check(r.status == 409 && has(r.body, "busy") && gui->lastOp.empty(), "a disc backup: 409 busy, the GUI is not asked");
    status->snapshot.discBackupRunning = false;
    check(cred("POST", "/api/v1/gui/update/install").status == 200 && gui->lastOp == "update.install", "install asks the GUI");
    check(cred("DELETE", "/api/v1/gui/update").status == 200 && gui->lastOp == "update.cancel", "cancel asks the GUI");
    check(cred("GET", "/api/v1/gui/update/install").status == 405 && cred("POST", "/api/v1/gui/update/nope").status == 404 && cred("PUT", "/api/v1/gui/update").status == 405, "wrong methods and paths");

    // Library jobs and the disc.
    gui->lastOp.clear();
    check(cred("GET", "/api/v1/library/scan").status == 200 && gui->lastOp == "job.get" && has(gui->lastArgs, "\"job\":\"scan\""), "GET a job asks the GUI");
    config.allowControl = false;
    a.setConfig(config);
    gui->lastOp.clear();
    check(cred("POST", "/api/v1/library/artwork").status == 403 && cred("DELETE", "/api/v1/library/artwork").status == 403 && cred("POST", "/api/v1/disc/start").status == 403 && cred("POST", "/api/v1/disc/backup", "{\"targetId\":\"usb0\"}").status == 403 && gui->lastOp.empty(), "starting and cancelling need Allow control");
    config.allowControl = true;
    a.setConfig(config);
    r = cred("POST", "/api/v1/library/artwork", "{\"reload\":true}");
    check(r.status == 200 && gui->lastOp == "job.start" && gui->lastArgs == "{\"job\":\"artwork\",\"reload\":true}", "a box art reload for the region passes on");
    r = cred("POST", "/api/v1/library/scan", "{\"systems\":[\"genesis\"]}");
    check(r.status == 200 && gui->lastOp == "job.start" && gui->lastArgs == "{\"job\":\"scan\",\"systems\":[\"genesis\"]}", "a scan of some systems passes the list on");
    check(cred("POST", "/api/v1/library/gameinfo").status == 200 && gui->lastArgs == "{\"job\":\"gameinfo\"}", "no body: every system");
    check(cred("POST", "/api/v1/library/scan", "junk").status == 400, "a bad body: 400");
    check(cred("DELETE", "/api/v1/library/gameinfo").status == 200 && gui->lastOp == "job.cancel", "cancel asks the GUI");
    check(cred("PUT", "/api/v1/library/scan").status == 405 && cred("GET", "/api/v1/library/nope").status == 404, "wrong method; unknown job");
    status->snapshot.discBackupRunning = true;
    gui->lastOp.clear();
    check(cred("POST", "/api/v1/library/scan").status == 409 && cred("POST", "/api/v1/disc/start").status == 409 && gui->lastOp.empty(), "a disc backup blocks jobs and the disc start");
    status->snapshot.discBackupRunning = false;
    status->snapshot.kiosk = true;
    check(cred("POST", "/api/v1/library/scan").status == 403 && cred("POST", "/api/v1/disc/backup", "{\"targetId\":\"usb0\"}").status == 403 && cred("GET", "/api/v1/disc").status == 200, "Kiosk mode: starting refused, reading fine");
    status->snapshot.kiosk = false;
    check(cred("GET", "/api/v1/disc").status == 200 && gui->lastOp == "disc.get" && cred("GET", "/api/v1/disc/backup").status == 200 && gui->lastOp == "disc.backup.get", "disc state and backup plan");
    check(cred("POST", "/api/v1/disc/start").status == 200 && gui->lastOp == "disc.start", "disc start asks the GUI");
    check(cred("POST", "/api/v1/disc/backup", "{}").status == 400 && cred("POST", "/api/v1/disc/backup", "{\"targetId\":\"usb0\"}").status == 200 && gui->lastOp == "disc.backup.start" && cred("DELETE", "/api/v1/disc/backup").status == 200 && gui->lastOp == "disc.backup.cancel", "backup start needs a targetId; cancel");
    check(cred("PUT", "/api/v1/disc").status == 405 && cred("GET", "/api/v1/disc/start").status == 405, "wrong methods");

    // The files between the service and the GUI.
    char tmpl[] = "/tmp/guicall-XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    api::GuiCallRequest req;
    req.id = "1-1-5";
    req.op = "achievements";
    req.args = "{\"a\":1}";
    req.time = long(time(nullptr));
    check(api::postGuiCall(dir, req) && api::hasGuiCalls(dir), "a call is written");
    const auto taken = api::takeGuiCalls(dir);
    check(taken.size() == 1 && taken[0].op == "achievements" && taken[0].args == "{\"a\":1}" && taken[0].id == "1-1-5" && !api::hasGuiCalls(dir), "the GUI takes it, once");
    req.id = "1-2-5";
    req.time -= 100;
    api::postGuiCall(dir, req);
    check(api::takeGuiCalls(dir).empty(), "an old call is dropped");
    api::GuiCallRequest bad = req;
    bad.id = "../x";
    check(!api::postGuiCall(dir, bad), "an id with a slash is refused");
    int code = 0;
    std::string body;
    check(!api::takeGuiReply(dir, "1-1-5", code, body), "no reply yet");
    api::writeGuiReply(dir, "1-1-5", 200, "{\"x\":1}\nmore");
    check(api::takeGuiReply(dir, "1-1-5", code, body) && code == 200 && body == "{\"x\":1}\nmore" && !api::takeGuiReply(dir, "1-1-5", code, body), "a reply is read once");
    auto link = api::makeGuiLink(dir);
    check(!link->call("achievements", "{}", 150, code, body) && !api::hasGuiCalls(dir), "no GUI: the call times out and is withdrawn");
    std::thread guiSide([&] {
        for (int i = 0; i < 100; ++i) {
            for (const auto &c : api::takeGuiCalls(dir)) api::writeGuiReply(dir, c.id, 200, "{\"op\":\"" + c.op + "\"}");
            usleep(20000);
        }
    });
    check(link->call("ping", "{}", 2000, code, body) && code == 200 && body == "{\"op\":\"ping\"}", "the link gets the GUI's reply");
    guiSide.join();
    std::system(("rm -rf " + dir).c_str());
}

struct FakeIcons : api::IconSource {
    std::vector<std::string> playlistIcons() override { return {"images", "controller", "star"}; }
    std::vector<std::string> allIcons() override { return {"controller", "images", "star", "zoom-in"}; }
    bool svg(const std::string &name, std::string &out) override {
        for (const std::string &n : allIcons()) if (n == name) { out = "<svg width=\"16\" height=\"16\" fill=\"currentColor\"><path d=\"M0 0\"/></svg>"; return true; }
        return false;
    }
};

void iconChecks() {
    std::printf("-- icons\n");
    auto store = std::make_shared<api::MemoryPlaylists>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    api::Api a(settings, std::make_shared<FakeStatus>(), std::make_shared<FakeLibrary>(), nullptr, store);
    a.setIcons(std::make_shared<FakeIcons>());
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.allowControl = true;
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string(), std::map<std::string, std::string> query = {}) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        q.query = std::move(query);
        return a.handle(q);
    };
    api::Response r = call("GET", "/api/v1/icons");
    check(r.status == 200 && has(r.body, "{\"name\":\"images\",\"playlist\":true}") && has(r.body, "\"total\":3") && !has(r.body, "zoom-in"), "the icon list is the curated set, in picker order");
    r = call("GET", "/api/v1/icons", "", {{"set", "all"}});
    check(has(r.body, "{\"name\":\"zoom-in\",\"playlist\":false}") && has(r.body, "\"total\":4"), "set=all lists every icon and marks the curated ones");
    r = call("GET", "/api/v1/icons", "", {{"q", "CON"}});
    check(has(r.body, "controller") && has(r.body, "\"total\":1"), "q narrows the list, case ignored");
    check(call("GET", "/api/v1/icons", "", {{"set", "x"}}).status == 400, "an unknown set: 400");
    r = call("GET", "/api/v1/icons/star");
    check(r.status == 200 && r.contentType == "image/svg+xml" && has(r.body, "currentColor"), "an icon comes as SVG");
    r = call("GET", "/api/v1/icons/star", "", {{"color", "ffcc00"}, {"size", "64"}});
    check(has(r.body, "#ffcc00") && has(r.body, "width=\"64\"") && !has(r.body, "currentColor"), "color and size are applied");
    check(call("GET", "/api/v1/icons/star", "", {{"color", "red;"}}).status == 400 && call("GET", "/api/v1/icons/star", "", {{"size", "9999"}}).status == 400, "a bad color or size: 400");
    check(call("GET", "/api/v1/icons/nope").status == 404 && call("GET", "/api/v1/icons/..%2Fx").status == 404 && call("POST", "/api/v1/icons/star").status == 405, "an unknown icon: 404, another method: 405");
    r = call("POST", "/api/v1/playlists", "{\"name\":\"Mine\",\"icon\":\"zoom-in\"}");
    check(r.status == 400 && has(r.body, "GET /icons"), "a playlist icon outside the curated set is refused with a pointer to the list");
    r = call("POST", "/api/v1/playlists", "{\"name\":\"Mine\",\"icon\":\"controller\"}");
    check(r.status == 201, "a curated icon is accepted");
    const std::string id = store->user.empty() ? "" : store->user[0].id;
    check(call("PATCH", "/api/v1/playlists/" + id, "{\"icon\":\"zoom-in\"}").status == 400 && call("PATCH", "/api/v1/playlists/" + id, "{\"icon\":\"star\"}").status == 200 && store->user[0].icon == "star", "the icon of a list can be changed, within the set");
    api::Response t = a.handle([&] { api::Request q = get("/mcp", "K7M29QXA"); q.method = "POST"; q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"set_playlist_icon\",\"arguments\":{\"playlistId\":\"" + id + "\",\"icon\":\"images\"}}}"; return q; }());
    check(has(t.body, "\"isError\":false") && store->user[0].icon == "images", "MCP: set_playlist_icon changes the icon");
    t = a.handle([&] { api::Request q = get("/mcp", "K7M29QXA"); q.method = "POST"; q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"list_icons\",\"arguments\":{\"q\":\"star\"}}}"; return q; }());
    check(has(t.body, "star") && has(t.body, "\"isError\":false"), "MCP: list_icons");
    t = a.handle([&] { api::Request q = get("/mcp", "K7M29QXA"); q.method = "POST"; q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"get_icon\",\"arguments\":{\"name\":\"star\"}}}"; return q; }());
    check(has(t.body, "<svg") && has(t.body, "\"isError\":false"), "MCP: get_icon returns the SVG text");
}


std::string readAll(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

void writeAll(const std::string &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

// A library over real files of the scratch folder, so rename and delete have something to work on.
struct FileLibrary : api::LibrarySource {
    std::vector<api::LibGame> nes, psx;
    bool invalidated = false;
    std::vector<api::LibSystem> systems() override { return {{"NES", "Consoles", false, long(nes.size()), false, true}, {"PSX", "Consoles", false, long(psx.size()), false, true}}; }
    bool gameInfoAvailable() override { return false; }
    std::vector<api::LibGame> gamesOf(const std::string &system, bool = false) override { return system == "NES" ? nes : system == "PSX" ? psx : std::vector<api::LibGame>(); }
    void invalidate() override { invalidated = true; }
    std::vector<std::string> favoritePaths() override { return {}; }
    std::vector<std::string> recentPaths() override { return {}; }
    long long fileSize(const std::string &) override { return 1; }
};

api::Request bodyStreamed(api::Request q, const std::string &data, size_t piece = 5) {
    q.method = "PATCH";
    q.contentLength = (long long)data.size();
    q.stream = [data, piece](const std::function<bool(const char *, size_t)> &receive) {
        for (size_t i = 0; i < data.size(); i += piece) if (!receive(data.data() + i, std::min(piece, data.size() - i))) return false;
        return true;
    };
    return q;
}

void hashChecks() {
    std::printf("-- hashes\n");
    api::Md5 m;
    m.update("a", 1);
    m.update("bc", 2);
    check(m.finish() == "900150983cd24fb0d6963f7d28e17f72", "MD5 of abc");
    api::Sha256 h;
    h.update("abc", 3);
    check(h.finish() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of abc");
    api::Sha256 big;
    const std::string block(1000, 'a');
    for (int i = 0; i < 1000; ++i) big.update(block.data(), block.size());
    check(big.finish() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "SHA-256 of a million a, in blocks");
    check(api::plainName("Sonic 1") && !api::plainName("../x") && !api::plainName("a/b") && !api::plainName(".hidden") && !api::plainName("a:b") && !api::plainName("") && !api::plainName("x "), "plain names");
    check(api::extensionOf("Game.NES") == ".nes" && api::extensionOf("noext").empty() && api::withoutExtension("a.b.nes") == "a.b", "extensions");
}

void installChecks() {
    std::printf("-- install: storage, uploads, rename, delete, BIOS, events\n");
    char templ[] = "/tmp/api_install_XXXXXX";
    const std::string root = mkdtemp(templ);
    const std::string sd = root + "/sd", usb = root + "/usb0", state = root + "/state", backup = root + "/bios-backup";
    for (const std::string &d : {sd, sd + "/games", sd + "/games/NES", sd + "/games/PSX", usb, usb + "/games", usb + "/games/NES", state}) mkdir(d.c_str(), 0755);
    auto install = std::make_shared<api::DirInstall>();
    install->addStorage("sd", "SD card", "sd", sd);
    install->addStorage("usb0", "USB 0", "usb", usb);
    install->addStorage("ro", "Read only", "usb", root + "/none", false);
    install->systems["NES"] = {"games/NES", {".nes", ".zip"}, false};
    install->systems["PSX"] = {"games/PSX", {".chd"}, true};
    auto lib = std::make_shared<FileLibrary>();
    auto store = std::make_shared<api::MemoryPlaylists>();
    auto status = std::make_shared<FakeStatus>();
    const std::string knownBios = "BIOS-v1", otherBios = "BIOS-ZZ";
    {
        api::Md5 md;
        md.update(knownBios.data(), knownBios.size());
        writeAll(root + "/catalog.tsv", "# test\nNES\tbios.rom\tgames/NES\t1\tNeeded by the core\tUS|" + std::to_string(knownBios.size()) + "|" + md.finish() + "\nPSX\tboot.rom\tgames/PSX\t0\tOptional\t\n");
    }
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.uploadDir = state;
    settings.biosCatalog = readAll(root + "/catalog.tsv");
    settings.biosBackupDir = backup;
    int signals = 0;
    settings.onDataChanged = [&] { ++signals; };
    api::Api a(settings, status, lib, nullptr, store);
    a.setInstall(install);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.allowControl = true;
    config.allowManageGames = true;
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string(), std::map<std::string, std::string> query = {}) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        q.query = std::move(query);
        return a.handle(q);
    };
    auto sendPart = [&](const std::string &id, long long offset, const std::string &data) {
        api::Request q = get("/api/v1/uploads/" + id, "K7M29QXA");
        q.uploadOffset = std::to_string(offset);
        return a.handle(bodyStreamed(q, data));
    };
    auto field = [](const std::string &json, const std::string &name) {
        JsonValue v;
        std::string e;
        parseJson(json, v, e);
        return v[name].asString();
    };

    // storage
    api::Response r = call("GET", "/api/v1/storage");
    check(r.status == 200 && has(r.body, "\"id\":\"sd\"") && has(r.body, "\"id\":\"usb0\"") && has(r.body, "\"freeBytes\":") && !has(r.body, root), "storage lists the devices with free space and no path");

    // permissions
    config.allowManageGames = false;
    a.setConfig(config);
    r = call("POST", "/api/v1/uploads", "{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":10}");
    check(r.status == 403 && has(r.body, "forbidden_read_only"), "an upload without Allow managing games: 403");
    check(call("DELETE", "/api/v1/games/nes/g1", "", {{"confirm", "true"}}).status == 403, "a delete without Allow managing games: 403");
    check(call("GET", "/api/v1/games/nes/g1/files").status == 403, "a download without Allow managing games: 403");
    config.allowManageGames = true;
    a.setConfig(config);
    status->snapshot.kiosk = true;
    check(call("POST", "/api/v1/uploads", "{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":10}").status == 403, "an upload in Kiosk mode: 403");
    status->snapshot.kiosk = false;

    {   // the GUI's own update is a job on the card too
        struct UpdatingGui : api::GuiLink {
            std::string phase = "downloading";
            bool call(const std::string &op, const std::string &, int, int &st, std::string &body) override {
                if (op != "update.get") return false;
                st = 200;
                body = "{\"phase\":\"" + phase + "\"}";
                return true;
            }
        };
        auto gui = std::make_shared<UpdatingGui>();
        a.setGui(gui);
        const std::string small = "{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"upd.nes\",\"sizeBytes\":10}";
        r = call("POST", "/api/v1/uploads", small);
        check(r.status == 409 && has(r.body, "updating itself"), "an upload while the GUI downloads its update: 409");
        gui->phase = "upToDate";
        r = call("POST", "/api/v1/uploads", small);
        check(r.status == 201, "an upload when the GUI is not updating: 201");
        if (r.status == 201) {
            const size_t at = r.body.find("\"id\":\"");
            const std::string id = r.body.substr(at + 6, r.body.find('"', at + 6) - at - 6);
            call("DELETE", "/api/v1/uploads/" + id);
        }
        a.setGui(nullptr);
    }

    // creating: every check before the first byte
    auto create = [&](const std::string &json) { return call("POST", "/api/v1/uploads", json); };
    check(create("{\"systemId\":\"nope\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":10}").status == 404, "an unknown system: 404");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"nope\",\"name\":\"a.nes\",\"sizeBytes\":10}").status == 404, "an unknown storage: 404");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"ro\",\"name\":\"a.nes\",\"sizeBytes\":10}").status == 400 || create("{\"systemId\":\"nes\",\"storageId\":\"ro\",\"name\":\"a.nes\",\"sizeBytes\":10}").status == 404, "a read-only storage is refused");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"../a.nes\",\"sizeBytes\":10}").status == 400, "a name with .. is refused");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a/b.nes\",\"sizeBytes\":10}").status == 400, "a name with a slash is refused");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.exe\",\"sizeBytes\":10}").status == 400, "an extension the system does not use is refused");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":0}").status == 400, "sizeBytes 0 is refused");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"folder\":\"..\",\"sizeBytes\":5}").status == 400, "a folder .. is refused");
    r = create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":9000000000000}");
    check(r.status == 507 && has(r.body, "no_space") && has(r.body, "\"freeBytes\":") && has(r.body, "\"neededBytes\":"), "a file that does not fit: 507 with the numbers");
    writeAll(sd + "/games/NES/there.nes", "x");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"there.nes\",\"sizeBytes\":5}").status == 409, "an existing file is never overwritten: 409 exists");
    status->snapshot.discBackupRunning = true;
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"a.nes\",\"sizeBytes\":5}").status == 409, "a disc backup running: 409 busy");
    status->snapshot.discBackupRunning = false;

    // a whole upload in parts, with a checksum
    const std::string content = "0123456789ABCDEFGHIJ";
    api::Sha256 sh;
    sh.update(content.data(), content.size());
    r = create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"Good Game.nes\",\"sizeBytes\":20,\"sha256\":\"" + sh.finish() + "\"}");
    check(r.status == 201 && header(r, "Location").find("/api/v1/uploads/") == 0 && has(r.body, "\"phase\":\"receiving\"") && has(r.body, "\"offset\":0"), "an upload opens with 201 and a Location");
    const std::string id = field(r.body, "id");
    check(access((sd + "/games/NES/Good Game.nes.part").c_str(), F_OK) == 0 && access((sd + "/games/NES/Good Game.nes").c_str(), F_OK) != 0, "only a .part file exists before the end");
    check(create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"Other.nes\",\"sizeBytes\":5}").status == 409, "a second upload while one runs: 409 busy");
    r = sendPart(id, 5, "56789");
    check(r.status == 409 && has(r.body, "offset_mismatch") && has(r.body, "\"offset\":0"), "a part at the wrong offset: 409 with the right offset");
    r = sendPart(id, 0, content.substr(0, 8));
    check(r.status == 200 && has(r.body, "\"offset\":8") && has(r.body, "\"phase\":\"receiving\"") && header(r, "Upload-Offset") == "8", "a part is stored and the offset moves");
    r = call("GET", "/api/v1/uploads/" + id);
    check(has(r.body, "\"offset\":8") && header(r, "Upload-Offset") == "8" && header(r, "Upload-Length") == "20", "GET and HEAD give the offset to resume from");
    r = call("GET", "/api/v1/uploads");
    check(has(r.body, id), "the list has the open upload");
    r = sendPart(id, 8, std::string(30, 'z'));
    check(r.status == 413, "a part past the announced size: 413");
    r = sendPart(id, 8, content.substr(8));
    check(r.status == 200 && has(r.body, "\"phase\":\"done\"") && has(r.body, "\"gameId\":\"" + api::gameIdOf(sd + "/games/NES/Good Game.nes") + "\""), "the last part finishes the upload and names the game");
    check(readAll(sd + "/games/NES/Good Game.nes") == content && access((sd + "/games/NES/Good Game.nes.part").c_str(), F_OK) != 0, "the file has its name, the content is whole, the .part is gone");
    check(install->added.size() == 1 && install->added[0] == sd + "/games/NES/Good Game.nes" && lib->invalidated && signals > 0, "the game was added to the library and the GUI was told");
    check(sendPart(id, 20, "x").status == 409, "a finished upload is not open any more");

    // a wrong checksum deletes the file
    r = create("{\"systemId\":\"nes\",\"storageId\":\"usb0\",\"name\":\"Bad.nes\",\"sizeBytes\":4,\"sha256\":\"" + std::string(64, 'a') + "\"}");
    check(r.status == 201, "an upload to the USB device");
    r = sendPart(field(r.body, "id"), 0, "abcd");
    check(r.status == 422 && has(r.body, "checksum_mismatch") && access((usb + "/games/NES/Bad.nes").c_str(), F_OK) != 0 && access((usb + "/games/NES/Bad.nes.part").c_str(), F_OK) != 0, "a wrong SHA-256: 422 and nothing is left");

    // cancel and resume after a restart
    r = create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"Half.nes\",\"sizeBytes\":10}");
    const std::string halfId = field(r.body, "id");
    sendPart(halfId, 0, "01234");
    {
        api::Api b(settings, status, lib, nullptr, store);
        b.setInstall(install);
        b.setConfig(config);
        api::Request q = get("/api/v1/uploads/" + halfId, "K7M29QXA");
        const api::Response again = b.handle(q);
        check(again.status == 200 && has(again.body, "\"offset\":5"), "a new service finds the open upload and its offset (state survives a restart)");
        api::Request part = get("/api/v1/uploads/" + halfId, "K7M29QXA");
        part.uploadOffset = "5";
        const api::Response done = b.handle(bodyStreamed(part, "56789"));
        check(done.status == 200 && has(done.body, "\"phase\":\"done\"") && readAll(sd + "/games/NES/Half.nes") == "0123456789", "the transfer is finished by the new service");
    }
    call("DELETE", "/api/v1/uploads/" + halfId);   // this service's own record of it; the file is done
    r = create("{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"Gone.nes\",\"sizeBytes\":10}");
    const std::string goneId = field(r.body, "id");
    check(call("DELETE", "/api/v1/uploads/" + goneId).status == 204 && access((sd + "/games/NES/Gone.nes.part").c_str(), F_OK) != 0 && call("GET", "/api/v1/uploads/" + goneId).status == 404, "cancel deletes the .part file");
    check(call("DELETE", "/api/v1/uploads/nope").status == 404, "cancel of an unknown upload: 404");

    // a disc game: a folder with a cue sheet and a track; a core running from the same device
    status->snapshot.coreName = "PSX";
    status->snapshot.gameSystem = "PSX";
    status->snapshot.gamePath = sd + "/games/PSX/Other Game/other.chd";
    check(create("{\"systemId\":\"psx\",\"storageId\":\"sd\",\"folder\":\"Disc One\",\"name\":\"disc.cue\",\"sizeBytes\":8}").status == 409, "a disc game running from the same device: upload refused (in_use)");
    status->snapshot.coreName = "MENU";
    status->snapshot.gamePath.clear();
    r = create("{\"systemId\":\"psx\",\"storageId\":\"sd\",\"folder\":\"Disc One\",\"name\":\"disc.cue\",\"sizeBytes\":8}");
    check(r.status == 201 && api::isDirectory(sd + "/games/PSX/Disc One"), "a disc game's folder is made below the system's folder");
    r = sendPart(field(r.body, "id"), 0, "FILE x\n\n");
    check(r.status == 200 && has(r.body, "\"phase\":\"done\"") && install->added.back() == sd + "/games/PSX/Disc One", "the folder is what is added to the library for a disc game");

    // rename and delete
    lib->nes = {{sd + "/games/NES/Good Game.nes", "Good Game", {}, {}}, {sd + "/games/NES/Two.nes", "Two", {{sd + "/games/NES/Two.nes", "A"}, {sd + "/games/NES/Two (B).nes", "B"}}, {}}};
    writeAll(sd + "/games/NES/Two.nes", "a");
    writeAll(sd + "/games/NES/Two (B).nes", "b");
    const std::string goodId = api::gameIdOf(sd + "/games/NES/Good Game.nes"), twoId = api::gameIdOf(sd + "/games/NES/Two.nes");
    r = call("GET", "/api/v1/games/nes/" + goodId + "/files");
    check(r.status == 200 && has(r.body, "\"name\":\"Good Game.nes\"") && !has(r.body, sd), "a game's files are listed by name");
    r = call("GET", "/api/v1/games/nes/" + goodId + "/files/content", "", {{"name", "Good Game.nes"}});
    check(r.status == 200 && r.filePath == sd + "/games/NES/Good Game.nes", "a file of the game is served");
    check(call("GET", "/api/v1/games/nes/" + goodId + "/files/content", "", {{"name", "Good Game.nes"}}).status == 429, "one download at a time");
    r = api::Response();
    check(call("GET", "/api/v1/games/nes/" + goodId + "/files/content", "", {{"name", "../x"}}).status == 404, "a name that is not in the list is not opened");
    store->favorites.push_back({"NES", sd + "/games/NES/Good Game.nes", "Good Game"});
    store->recent.push_back({"NES", sd + "/games/NES/Good Game.nes", "Good Game"});
    check(call("PATCH", "/api/v1/games/nes/" + goodId, "{\"name\":\"a/b\"}").status == 400, "rename: a bad name is refused");
    check(call("PATCH", "/api/v1/games/nes/" + goodId, "{\"name\":\"there\"}").status == 409, "rename: a name that is taken: 409 exists");
    r = call("PATCH", "/api/v1/games/nes/" + twoId, "{\"name\":\"Zwei\"}");
    check(r.status == 409 && has(r.body, "needs_version"), "rename: several versions without versionId: needs_version");
    status->snapshot.coreName = "NES";
    status->snapshot.gamePath = sd + "/games/NES/Good Game.nes";
    check(call("PATCH", "/api/v1/games/nes/" + goodId, "{\"name\":\"Better\"}").status == 409, "rename: refused while the game runs (in_use)");
    status->snapshot.coreName = "MENU";
    status->snapshot.gamePath.clear();
    r = call("PATCH", "/api/v1/games/nes/" + goodId, "{\"name\":\"Better Game\"}");
    check(r.status == 200 && has(r.body, "\"title\":\"Better Game\"") && has(r.body, "\"gameId\":\"" + api::gameIdOf(sd + "/games/NES/Better Game.nes") + "\""), "rename: the answer is the game with its new id");
    check(readAll(sd + "/games/NES/Better Game.nes") == content && access((sd + "/games/NES/Good Game.nes").c_str(), F_OK) != 0, "rename: the file has the new name and the extension stayed");
    check(store->favorites.size() == 1 && store->favorites[0].path == sd + "/games/NES/Better Game.nes" && store->recent.empty(), "rename: the favorite follows, the entry in Recently played is dropped");
    check(!install->removed.empty() && install->moved.size() == 1, "rename: the library list was told");
    check(call("PATCH", "/api/v1/games/nes/" + twoId, "{\"name\":\"Zwei\",\"versionId\":\"" + api::versionIdOf(sd + "/games/NES/Two (B).nes") + "\"}").status == 200 && access((sd + "/games/NES/Zwei.nes").c_str(), F_OK) == 0, "rename: one version by versionId");
    check(call("DELETE", "/api/v1/games/nes/" + twoId).status == 400, "delete: without confirm=true: 400");
    check(access((sd + "/games/NES/Two.nes").c_str(), F_OK) == 0, "delete: nothing was deleted without confirm");
    r = call("DELETE", "/api/v1/games/nes/" + twoId, "", {{"confirm", "true"}, {"versionId", api::versionIdOf(sd + "/games/NES/Two.nes")}});
    check(r.status == 204 && access((sd + "/games/NES/Two.nes").c_str(), F_OK) != 0 && access((sd + "/games/NES/Zwei.nes").c_str(), F_OK) == 0, "delete: one version only");
    lib->nes = {{sd + "/games/NES/Better Game.nes", "Better Game", {}, {}}};
    r = call("DELETE", "/api/v1/games/nes/" + api::gameIdOf(sd + "/games/NES/Better Game.nes"), "", {{"confirm", "true"}});
    check(r.status == 204 && access((sd + "/games/NES/Better Game.nes").c_str(), F_OK) != 0 && store->favorites.empty(), "delete: the file goes and so does the favorite");
    check(call("DELETE", "/api/v1/games/nes/gnope", "", {{"confirm", "true"}}).status == 404, "delete: an unknown game: 404");
    // a ROM inside a zip: no file of its own
    writeAll(sd + "/games/NES/Set.zip", "zip");
    lib->nes = {{sd + "/games/NES/Set.zip/Inner.nes", "Inner", {}, {}}};
    const std::string innerId = api::gameIdOf(sd + "/games/NES/Set.zip/Inner.nes");
    const size_t told = install->removed.size();
    r = call("DELETE", "/api/v1/games/nes/" + innerId, "", {{"confirm", "true"}});
    check(r.status == 409 && has(r.body, "in_archive") && install->removed.size() == told, "delete: a ROM inside a zip is refused and stays listed");
    r = call("PATCH", "/api/v1/games/nes/" + innerId, "{\"name\":\"Other\"}");
    check(r.status == 409 && has(r.body, "in_archive") && access((sd + "/games/NES/Set.zip").c_str(), F_OK) == 0, "rename: the same, and the zip is as it was");
    r = call("GET", "/api/v1/games/nes/" + innerId + "/files");
    check(r.status == 200 && has(r.body, "\"name\":\"Set.zip\""), "files: the zip it is in");

    // a disc game: cue, its track, an unrelated file stays, the folder stays because it is not empty
    mkdir((sd + "/games/PSX/Disc Two").c_str(), 0755);
    writeAll(sd + "/games/PSX/Disc Two/d.cue", "FILE \"d.bin\" BINARY\n  TRACK 01 MODE2/2352\n");
    writeAll(sd + "/games/PSX/Disc Two/d.bin", "bin");
    writeAll(sd + "/games/PSX/Disc Two/notes.txt", "mine");
    lib->psx = {{sd + "/games/PSX/Disc Two", "Disc Two", {}, {}}};
    r = call("DELETE", "/api/v1/games/psx/" + api::gameIdOf(sd + "/games/PSX/Disc Two"), "", {{"confirm", "true"}});
    check(r.status == 204 && access((sd + "/games/PSX/Disc Two/d.bin").c_str(), F_OK) != 0 && access((sd + "/games/PSX/Disc Two/d.cue").c_str(), F_OK) != 0 && access((sd + "/games/PSX/Disc Two/notes.txt").c_str(), F_OK) == 0, "delete: a disc game loses its cue and tracks, never a file it was not told about");
    check(api::isDirectory(sd + "/games/PSX/Disc Two"), "delete: the folder stays while something is in it");

    // BIOS
    r = call("GET", "/api/v1/bios");
    check(r.status == 200 && has(r.body, "\"name\":\"bios.rom\"") && has(r.body, "\"status\":\"missing\"") && has(r.body, "Put the file bios.rom into the folder games/NES") && has(r.body, "https://takiiiiiiii.github.io/MiSTer_FPGA_BIOS_Checker/") && !has(r.body, "http://") && !has(r.body, root), "BIOS: a missing file with a hint that names the folder and the BIOS checker page, no other link");
    {   // the checker page is the one address a hint carries: no other link, and no link to a file
        std::string rest = r.body;
        for (const char *url = "https://takiiiiiiii.github.io/MiSTer_FPGA_BIOS_Checker/"; rest.find(url) != std::string::npos;) rest.erase(rest.find(url), std::string(url).size());
        check(!has(rest, "https://") && !has(rest, "ftp://"), "BIOS: no link besides the checker page");
    }
    check(has(r.body, "\"systems\":[{\"systemId\":\"nes\",\"required\":1,\"ok\":0,\"missing\":1}"), "BIOS: the summary counts required files per system");
    const std::string biosId = field(call("GET", "/api/v1/bios", "", {{"systemId", "nes"}}).body.substr(call("GET", "/api/v1/bios", "", {{"systemId", "nes"}}).body.find("{\"id\"")), "id");
    check(!biosId.empty() && biosId[0] == 'b', "BIOS: ids are opaque");
    check(call("GET", "/api/v1/bios", "", {{"status", "problem"}, {"required", "false"}}).status == 200 && call("GET", "/api/v1/bios", "", {{"status", "nope"}}).status == 400, "BIOS: filters");
    r = call("GET", "/api/v1/bios/" + biosId);
    check(has(r.body, "\"versions\":[{\"label\":\"US\"") && has(r.body, "\"slots\":[\"sd\",\"usb0\""), "BIOS: one entry has versions and slots");
    r = call("POST", "/api/v1/uploads", "{\"kind\":\"bios\",\"biosId\":\"" + biosId + "\",\"sizeBytes\":" + std::to_string(otherBios.size()) + "}");
    check(r.status == 201 && api::isDirectory(sd + "/games/NES"), "BIOS: an upload names the slot, not the file");
    r = sendPart(field(r.body, "id"), 0, otherBios);
    check(r.status == 422 && has(r.body, "bios_unknown") && access((sd + "/games/NES/bios.rom").c_str(), F_OK) != 0, "BIOS: an unknown hash is refused and deleted");
    r = call("POST", "/api/v1/uploads", "{\"kind\":\"bios\",\"biosId\":\"" + biosId + "\",\"sizeBytes\":" + std::to_string(otherBios.size()) + ",\"acceptUnknown\":true}");
    sendPart(field(r.body, "id"), 0, otherBios);
    check(readAll(sd + "/games/NES/bios.rom") == otherBios && has(call("GET", "/api/v1/bios/" + biosId).body, "\"status\":\"unknownVersion\""), "BIOS: acceptUnknown stores it, the check says unknown version");
    check(call("POST", "/api/v1/uploads", "{\"kind\":\"bios\",\"biosId\":\"" + biosId + "\",\"sizeBytes\":7}").status == 409, "BIOS: an existing file needs replace");
    r = call("POST", "/api/v1/uploads", "{\"kind\":\"bios\",\"biosId\":\"" + biosId + "\",\"sizeBytes\":" + std::to_string(knownBios.size()) + ",\"replace\":true}");
    r = sendPart(field(r.body, "id"), 0, knownBios);
    check(r.status == 200 && readAll(sd + "/games/NES/bios.rom") == knownBios, "BIOS: replace swaps the file");
    check(has(call("GET", "/api/v1/bios/" + biosId).body, "\"status\":\"ok\"") && has(call("GET", "/api/v1/bios/" + biosId).body, "\"matched\":\"US\""), "BIOS: a known version is ok");
    {   // the same BIOS on the SD card and on a USB drive: a wrong copy on either is what the check reports
        writeAll(usb + "/games/NES/bios.rom", otherBios);
        check(has(call("GET", "/api/v1/bios/" + biosId).body, "\"status\":\"unknownVersion\""), "BIOS: a wrong copy on the USB drive shows although the SD copy is good");
        remove((usb + "/games/NES/bios.rom").c_str());
        check(has(call("GET", "/api/v1/bios/" + biosId).body, "\"status\":\"ok\""), "BIOS: with the wrong copy gone it is ok again");
    }
    bool kept = false;
    if (DIR *d = opendir(backup.c_str())) { while (const dirent *e = readdir(d)) if (std::string(e->d_name).find("bios.rom") != std::string::npos) kept = true; closedir(d); }
    check(kept, "BIOS: the replaced file was kept in the backup folder");
    check(call("DELETE", "/api/v1/bios/" + biosId).status == 400, "BIOS: delete needs confirm");
    check(call("DELETE", "/api/v1/bios/" + biosId, "", {{"confirm", "true"}}).status == 204 && access((sd + "/games/NES/bios.rom").c_str(), F_OK) != 0, "BIOS: delete removes the file");
    r = call("POST", "/api/v1/bios/check");
    check(r.status == 202, "BIOS: a check starts");
    for (int i = 0; i < 100 && !has(call("GET", "/api/v1/bios/check").body, "\"phase\":\"done\""); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    check(has(call("GET", "/api/v1/bios/check").body, "\"phase\":\"done\"") && has(call("GET", "/api/v1/bios/check").body, "\"total\":2"), "BIOS: the check runs through and counts the entries");
    config.allowControl = false;
    a.setConfig(config);
    check(call("POST", "/api/v1/bios/check").status == 403, "BIOS: the check needs Allow control");
    config.allowControl = true;
    a.setConfig(config);

    // events
    r = call("GET", "/api/v1/events");
    check(r.status == 200 && r.contentType == "text/event-stream" && r.events, "events: a stream opens");
    api::Response second = call("GET", "/api/v1/events");
    check(second.status == 200 && call("GET", "/api/v1/events").status == 429, "events: a third stream: 429");
    second = api::Response();
    a.pollEvents();
    status->snapshot.coreName = "SNES";
    a.pollEvents();
    const std::string block = r.events->next(0.2);
    check(has(block, "event: status\ndata: {") && has(block, "SNES"), "events: a change of the status is sent as an event");
    check(r.events->next(0.05) == ": keep-alive\n\n", "events: a quiet stream gets a comment line");
    status->snapshot.coreName = "MENU";
    status->snapshot.libraryScanRunning = true;
    a.pollEvents();
    status->snapshot.libraryScanRunning = false;
    status->snapshot.coreName = "MENU";

    // MCP
    auto tool = [&](const std::string &name, const std::string &args) {
        api::Request q = get("/mcp", "K7M29QXA");
        q.method = "POST";
        q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" + name + "\",\"arguments\":" + args + "}}";
        return a.handle(q);
    };
    check(has(tool("list_storage", "{}").body, "SD card"), "MCP: list_storage");
    r = tool("prepare_upload", "{\"systemId\":\"nes\",\"storageId\":\"sd\",\"name\":\"Mcp.nes\",\"sizeBytes\":12,\"localFile\":\"/home/me/Mcp.nes\"}");
    check(has(r.body, "MISTER_TOKEN") && has(r.body, "/home/me/Mcp.nes") && has(r.body, "Upload-Offset") && !has(r.body, "K7M29QXA") && has(r.body, "\"isError\":false"), "MCP: prepare_upload gives the commands and never the token");
    check(has(tool("list_uploads", "{}").body, "Mcp.nes"), "MCP: list_uploads");
    check(has(tool("cancel_upload", "{\"fileId\":\"unknown\"}").body, "\"isError\":true"), "MCP: cancel_upload of an unknown upload is a tool error");
    {
        JsonValue open;
        std::string e;
        parseJson(call("GET", "/api/v1/uploads").body, open, e);
        for (const JsonValue &u : open["items"].items) call("DELETE", "/api/v1/uploads/" + u["id"].asString());
    }
    lib->nes = {{sd + "/games/NES/Zwei.nes", "Zwei", {}, {}}};
    r = tool("delete_game", "{\"systemId\":\"nes\",\"gameId\":\"" + api::gameIdOf(sd + "/games/NES/Zwei.nes") + "\"}");
    check(has(r.body, "\"isError\":true") && access((sd + "/games/NES/Zwei.nes").c_str(), F_OK) == 0, "MCP: delete_game without confirm is refused");
    r = tool("delete_game", "{\"systemId\":\"nes\",\"gameId\":\"" + api::gameIdOf(sd + "/games/NES/Zwei.nes") + "\",\"confirm\":true}");
    check(has(r.body, "\"isError\":false") && access((sd + "/games/NES/Zwei.nes").c_str(), F_OK) != 0, "MCP: delete_game with confirm");
    check(has(tool("get_bios_status", "{\"systemId\":\"nes\"}").body, "bios.rom") && has(tool("get_bios_check", "{}").body, "phase"), "MCP: get_bios_status and get_bios_check");

    std::system(("rm -rf '" + root + "'").c_str());
}

void backupChecks() {
    std::printf("-- GUI settings backup and restore\n");
    char templ[] = "/tmp/api-backup-XXXXXX";
    const std::string root = mkdtemp(templ);
    writeAll(root + "/favorites.txt", "/a/one.sfc\n");
    writeAll(root + "/preferences.txt", "view=list\n");
    writeAll(root + "/thegamesdb-settings.ini", "apikey=SECRETVALUE\n");
    writeAll(root + "/script.sh", "#!/bin/sh\necho BACKUP_PATH=/media/usb0/mister-pat-backups/x.tar.gz\n");
    chmod((root + "/script.sh").c_str(), 0755);
    struct RestoreGui : api::GuiLink {
        std::string lastOp, lastArgs;
        bool call(const std::string &op, const std::string &args, int, int &status, std::string &body) override {
            lastOp = op; lastArgs = args; status = 200; body = "{\"restored\":[\"favorites.txt\"],\"restartRequired\":false}"; return true;
        }
    };
    auto gui = std::make_shared<RestoreGui>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    settings.backupRoot = root;
    settings.backupScript = root + "/script.sh";
    settings.stageDir = root;
    auto status = std::make_shared<FakeStatus>();
    status->snapshot.guiShowing = true;
    api::Api a(settings, status, std::make_shared<FakeLibrary>());
    a.setGui(gui);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.allowControl = false;
    a.setConfig(config);
    auto call = [&](const std::string &method, const std::string &path, const std::string &body = std::string(), const std::map<std::string, std::string> &query = {}) {
        api::Request q = get(path, "K7M29QXA");
        q.method = method;
        q.body = body;
        for (const auto &kv : query) q.query[kv.first] = kv.second;
        return a.handle(q);
    };
    api::Response r = call("GET", "/api/v1/gui/backup");
    check(r.status == 200 && r.contentType == "application/gzip" && r.body.size() > 20 && (unsigned char)r.body[0] == 0x1f, "GET /gui/backup: a tar.gz, with read-only access");
    check(r.body.find("SECRETVALUE") == std::string::npos, "the archive holds no key file unless asked (compressed, so the check is the name list below)");
    const std::string archive = r.body;
    writeAll(root + "/probe.tar.gz", archive);
    const std::vector<std::string> names = api::backupNames(root + "/probe.tar.gz");
    check(names.size() == 2 && names[0] == "favorites.txt", "the archive holds the favorites and the preferences, not the key file");
    check(call("GET", "/api/v1/gui/backup", "", {{"includeKeys", "true"}}).status == 403, "includeKeys without Allow control: 403");
    check(call("POST", "/api/v1/gui/backup").status == 403, "POST /gui/backup without Allow control: 403");
    check(call("POST", "/api/v1/gui/restore", archive, {{"confirm", "true"}}).status == 403, "restore without Allow control: 403");

    config.allowControl = true;
    a.setConfig(config);
    r = call("GET", "/api/v1/gui/backup", "", {{"includeKeys", "true"}});
    writeAll(root + "/probe.tar.gz", r.body);
    check(r.status == 200 && api::backupNames(root + "/probe.tar.gz").size() == 3, "includeKeys=true with Allow control: the key file is in");
    r = call("POST", "/api/v1/gui/backup");
    check(r.status == 200 && has(r.body, "/media/usb0/mister-pat-backups/x.tar.gz"), "POST /gui/backup: the path the script reports");
    check(call("POST", "/api/v1/gui/restore", archive).status == 400, "restore without confirm: 400");
    check(call("POST", "/api/v1/gui/restore", "not an archive at all, long enough", {{"confirm", "true"}}).status == 400, "restore with something that is no archive: 400");
    r = call("POST", "/api/v1/gui/restore", archive, {{"confirm", "true"}});
    check(r.status == 200 && gui->lastOp == "backup.restore" && has(gui->lastArgs, "favorites.txt") && has(gui->lastArgs, "restore.tar.gz"), "restore: the GUI is asked with the archive and its names");
    FILE *gone = fopen((root + "/restore.tar.gz").c_str(), "rb");
    check(gone == nullptr, "the staged archive is removed afterwards");
    if (gone) fclose(gone);
    r = call("POST", "/api/v1/gui/restore", archive, {{"confirm", "true"}});
    check(r.status == 200, "a second restore works too");
    status->snapshot.guiShowing = false;
    check(call("POST", "/api/v1/gui/restore", archive, {{"confirm", "true"}}).status == 409, "restore with a core running: 409, the GUI must be on screen");

    // PUT /games/{uid}/artworks/boxart: a picture of the client becomes the game's box art.
    status->snapshot.guiShowing = true;
    const std::string uid = api::gameUidOf("Genesis", "/g/Sonic.md");
    const std::string url = "/api/v1/games/" + uid + "/artworks/boxart";
    const std::string png = std::string("\x89PNG\r\n\x1a\n") + "0123456789";
    config.allowControl = false;
    a.setConfig(config);
    check(call("PUT", url, png).status == 403, "box art upload without Allow control: 403");
    config.allowControl = true;
    a.setConfig(config);
    gui->lastOp.clear();
    check(call("PUT", url, "GIF89a not a picture, long enough").status == 415 && gui->lastOp.empty(), "box art upload of something that is no PNG or JPEG: 415, the GUI is not asked");
    check(call("PUT", "/api/v1/games/genesis.g000000000000/artworks/boxart", png).status == 404, "box art upload for an unknown game: 404");
    r = call("PUT", url, png);
    check(r.status == 200 && gui->lastOp == "boxart.set" && has(gui->lastArgs, "/g/Sonic.md") && has(gui->lastArgs, "Genesis") && has(gui->lastArgs, "boxart-upload.img"), "box art upload: the GUI is asked with the system, the game and the staged file");
    FILE *staged = fopen((root + "/boxart-upload.img").c_str(), "rb");
    check(staged == nullptr, "the staged picture is removed afterwards");
    if (staged) fclose(staged);
    check(call("PUT", url, std::string("\xff\xd8\xff\xe0", 4) + "0123456789").status == 200, "box art upload of a JPEG");
    status->snapshot.guiShowing = false;
    check(call("PUT", url, png).status == 409, "box art upload with a core running: 409");
    status->snapshot.guiShowing = true;
    {   // MCP: the tool checks the game and hands out the command; it never carries the bytes or the token
        api::Request q = get("/mcp", "K7M29QXA");
        q.method = "POST";
        q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"prepare_boxart_upload\",\"arguments\":{\"uid\":\"" + uid + "\",\"localFile\":\"/home/me/cover.jpg\"}}}";
        r = a.handle(q);
        check(has(r.body, "-X PUT") && has(r.body, "/home/me/cover.jpg") && has(r.body, "image/jpeg") && has(r.body, uid + "/artworks/boxart") && has(r.body, "MISTER_TOKEN") && !has(r.body, "K7M29QXA") && has(r.body, "\"isError\":false"), "MCP: prepare_boxart_upload gives the command and never the token");
        auto mcpCall = [&](const std::string &name, const std::string &arguments) {
            q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}}";
            return a.handle(q);
        };
        // The pieces: open (13 bytes: the PNG signature and five more), two pieces, then set.
        gui->lastOp.clear();
        r = mcpCall("begin_file_upload", "{\"sizeBytes\":13}");
        const size_t at = r.body.find("\"id\":\"");
        const std::string upId = at == std::string::npos ? std::string() : r.body.substr(at + 6, 16);
        check(has(r.body, "\"offset\":0") && has(r.body, "\"isError\":false") && upId.size() == 16, "MCP: begin_file_upload gives an id");
        check(has(mcpCall("set_game_boxart", "{\"uid\":\"" + uid + "\",\"fileId\":\"" + upId + "\"}").body, "is not complete") && gui->lastOp.empty(), "MCP: set_game_boxart before the picture is complete is refused");
        r = mcpCall("upload_file_chunk", "{\"fileId\":\"" + upId + "\",\"offset\":0,\"dataBase64\":\"iVBORw0KGgo=\"}");   // the 8 signature bytes
        check(has(r.body, "\"offset\":8") && has(r.body, "\"complete\":false"), "MCP: a piece is added, the answer says how far");
        check(has(mcpCall("upload_file_chunk", "{\"fileId\":\"" + upId + "\",\"offset\":3,\"dataBase64\":\"MDEyMzQ=\"}").body, "does not start where the upload stands"), "MCP: a piece at the wrong offset is refused, with the offset to use");
        check(has(mcpCall("upload_file_chunk", "{\"fileId\":\"" + upId + "\",\"offset\":8,\"dataBase64\":\"not base64!\"}").body, "\"isError\":true"), "MCP: a piece that is no base64 is a tool error");
        r = mcpCall("upload_file_chunk", "{\"fileId\":\"" + upId + "\",\"offset\":8,\"dataBase64\":\"MDEyMzQ=\"}");   // five bytes: 01234
        check(has(r.body, "\"offset\":13") && has(r.body, "\"complete\":true"), "MCP: the last piece completes the upload");
        check(has(mcpCall("get_file_upload", "{\"fileId\":\"" + upId + "\"}").body, "\"complete\":true"), "MCP: get_file_upload");
        r = mcpCall("set_game_boxart", "{\"uid\":\"" + uid + "\",\"fileId\":\"" + upId + "\"}");
        check(has(r.body, "\"isError\":false") && gui->lastOp == "boxart.set" && has(gui->lastArgs, upId), "MCP: set_game_boxart sets the finished upload");
        check(has(mcpCall("get_file_upload", "{\"fileId\":\"" + upId + "\"}").body, "\"isError\":true"), "the finished upload is gone afterwards");
        r = mcpCall("begin_file_upload", "{\"sizeBytes\":9999999}");
        check(has(r.body, "\"isError\":true"), "MCP: a picture over 4 MB is refused at the start");
        q.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"prepare_boxart_upload\",\"arguments\":{\"uid\":\"genesis.g000000000000\"}}}";
        check(has(a.handle(q).body, "\"isError\":true"), "MCP: prepare_boxart_upload for an unknown game is a tool error");
    }
}

void deviceStatusChecks() {
    std::printf("-- device status\n");
    const std::string root = "/tmp/api_test_proc_" + std::to_string(getpid());
    auto make = [&](const std::string &pid, const std::string &comm, const std::string &cmdline) {
        mkdir(root.c_str(), 0755);
        mkdir((root + "/" + pid).c_str(), 0755);
        { std::ofstream(root + "/" + pid + "/comm") << comm << "\n"; }
        { std::ofstream out(root + "/" + pid + "/cmdline", std::ios::binary); out.write(cmdline.data(), std::streamsize(cmdline.size())); }
    };
    const std::string core = root + "_core";
    { std::ofstream(core) << "SNES\n"; }
    make("100", "bash", std::string("bash\0", 5));
    make("200", "mister-gui", std::string("mister-gui\0--api-service\0", 25));
    make("201", "mister-gui", std::string("mister-gui\0--attract\0", 21));
    api::DeviceStatus s(core, root);
    api::StatusSnapshot snap = s.read();
    check(snap.coreName == "SNES", "the core name comes from Main's file");
    check(!snap.guiShowing, "the service and the attract helper are not the GUI: a core runs");
    make("300", "mister-gui", std::string("mister-gui\0", 11));
    check(s.read().guiShowing, "a mister-gui without a helper option is the GUI");
    api::DeviceStatus none("/tmp/does-not-exist-core-file", root);
    check(none.read().coreName == "MENU", "no core file: the menu");

    for (const char *pid : {"100", "200", "201", "300"}) {
        std::remove((root + "/" + pid + "/comm").c_str());
        std::remove((root + "/" + pid + "/cmdline").c_str());
        rmdir((root + "/" + pid).c_str());
    }
    rmdir(root.c_str());
    std::remove(core.c_str());
}

}  // namespace

struct FakeKeys : api::KeyInput {
    bool present = true, fail = false;
    std::vector<api::KeyStroke> sent;
    bool available() override { return present; }
    std::vector<api::PadInfo> pads() override { return {{"pad-045e-028e-0", "Xbox 360 pad", 0x045e, 0x028e, {"a", "b", "start", "up", "left"}, "event3"}}; }
    std::vector<api::KeyStroke> padSent;
    std::string padSentTo;
    bool sendPad(const api::PadInfo &pad, const std::vector<api::KeyStroke> &strokes, std::string &error) override {
        if (fail) { error = "boom"; return false; }
        padSentTo = pad.id;
        padSent.insert(padSent.end(), strokes.begin(), strokes.end());
        return true;
    }
    bool send(const std::vector<api::KeyStroke> &strokes, std::string &error) override {
        if (fail) { error = "boom"; return false; }
        sent.insert(sent.end(), strokes.begin(), strokes.end());
        return true;
    }
};

void controllerChecks() {
    std::printf("-- controller keys\n");
    auto fakeStatus = std::make_shared<FakeStatus>();
    auto keys = std::make_shared<FakeKeys>();
    api::ApiSettings settings;
    settings.hostNames = {"mister"};
    api::Api a(settings, fakeStatus);
    a.setKeys(keys);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    a.setConfig(config);
    auto post = [&](const std::string &body) {
        api::Request q = get("/api/v1/controller/keyboard/press", "K7M29QXA");
        q.method = "POST";
        q.body = body;
        return a.handle(q);
    };
    api::Response r = a.handle(get("/api/v1/controller", "K7M29QXA"));
    check(r.status == 200 && has(r.body, "\"id\":\"keyboard\"") && has(r.body, "\"id\":\"pad-045e-028e-0\"") && has(r.body, "Xbox 360 pad") && has(r.body, "\"vendorId\":1118") && !has(r.body, "\"keys\""), "GET /controller lists the keyboard and the connected pads without Allow control");
    r = a.handle(get("/api/v1/controller/keyboard", "K7M29QXA"));
    check(r.status == 200 && has(r.body, "\"available\":true") && has(r.body, "\"space\"") && has(r.body, "\"name\":\"skip\",\"key\":\"space\"") && has(r.body, "\"maxKeys\":16"), "GET /controller/keyboard: the key names, the aliases and the limits");
    r = a.handle(get("/api/v1/controller/pad-045e-028e-0", "K7M29QXA"));
    check(r.status == 200 && has(r.body, "\"kind\":\"gamepad\"") && has(r.body, "\"productId\":654"), "GET /controller/{id} of a pad");
    check(a.handle(get("/api/v1/controller/nope", "K7M29QXA")).status == 404 && a.handle(get("/api/v1/controller/keyboard/other", "K7M29QXA")).status == 404, "an unknown controller or action: 404");
    check(a.handle(get("/api/v1/controller", "WRONG123")).status == 401, "the list needs the token");
    r = post("{\"keys\":[\"space\"]}");
    check(r.status == 403 && has(r.body, "forbidden_read_only") && keys->sent.empty(), "Allow control off: 403, nothing is pressed");
    config.allowControl = true;
    a.setConfig(config);
    r = post("{\"keys\":[\"space\"]}");
    check(r.status == 200 && has(r.body, "\"sent\":1") && keys->sent.size() == 1 && keys->sent[0].codes == std::vector<int>{57} && keys->sent[0].holdMs == 80, "space is pressed, with the default hold");
    r = post("{\"keys\":[\"skip\",\"Ctrl+Alt+F12\",\"down\",\"ok\"],\"holdMs\":200,\"gapMs\":0}");
    check(r.status == 200 && keys->sent.size() == 5 && keys->sent[1].codes == std::vector<int>{57} && keys->sent[2].codes == (std::vector<int>{29, 56, 88}) && keys->sent[3].codes == std::vector<int>{108} && keys->sent[4].codes == std::vector<int>{28} && keys->sent[2].holdMs == 200 && keys->sent[2].gapMs == 0, "aliases, a combination (any case), the order and the timing");
    r = post("{\"key\":\"menu\"}");
    check(r.status == 200 && keys->sent.back().codes == std::vector<int>{88}, "one key as key");
    const size_t before = keys->sent.size();
    check(post("{\"keys\":[\"banana\"]}").status == 400 && post("{\"keys\":[]}").status == 400 && post("{}").status == 400 && post("not json").status == 400, "an unknown key, no keys, nothing, no JSON: 400");
    check(post("{\"keys\":[\"a\"],\"holdMs\":5}").status == 400 && post("{\"keys\":[\"a\"],\"holdMs\":5000}").status == 400 && post("{\"keys\":[\"a\"],\"gapMs\":-1}").status == 400, "timing outside the limits: 400");
    std::string many = "{\"keys\":[";
    for (int i = 0; i < 17; ++i) many += i ? ",\"a\"" : "\"a\"";
    check(post(many + "]}").status == 400, "more than 16 keys: 400");
    check(post("{\"keys\":[\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\",\"a\"],\"holdMs\":400,\"gapMs\":400}").status == 400, "more than 6 seconds in all: 400");
    check(keys->sent.size() == before, "refused requests press nothing");
    keys->fail = true;
    r = post("{\"keys\":[\"a\"]}");
    check(r.status == 502 && has(r.body, "input_failed") && has(r.body, "boom"), "a failed send: 502 with the reason");
    keys->fail = false;
    keys->present = false;
    check(post("{\"keys\":[\"a\"]}").status == 502 && has(a.handle(get("/api/v1/controller", "K7M29QXA")).body, "\"available\":false"), "no virtual input device: 502, and the list says so");
    keys->present = true;
    fakeStatus->snapshot.kiosk = true;
    check(post("{\"keys\":[\"a\"]}").status == 403, "Kiosk mode: 403");
    fakeStatus->snapshot.kiosk = false;
    check(a.handle(get("/api/v1/controller/keyboard/press", "K7M29QXA")).status == 405, "GET on the press route: 405");
    auto pad = [&](const std::string &body, const std::string &id = "pad-045e-028e-0") {
        api::Request pp = get("/api/v1/controller/" + id + "/press", "K7M29QXA");
        pp.method = "POST";
        pp.body = body;
        return a.handle(pp);
    };
    check(a.handle(get("/api/v1/controller/pad-045e-028e-0", "K7M29QXA")).body.find("\"buttons\":[\"a\",\"b\",\"start\",\"up\",\"left\"]") != std::string::npos, "a pad lists the buttons it has");
    r = pad("{\"buttons\":[\"A\",\"up\",\"a+start\",\"0x132\"],\"holdMs\":100}");
    check(r.status == 200 && has(r.body, "\"sent\":4") && keys->padSentTo == "pad-045e-028e-0" && keys->padSent.size() == 4 && keys->padSent[0].codes == std::vector<int>{0x130} && keys->padSent[1].codes == std::vector<int>{api::kPadUp}
          && keys->padSent[2].codes == (std::vector<int>{0x130, 0x13b}) && keys->padSent[3].codes == std::vector<int>{0x132} && keys->padSent[0].holdMs == 100, "a pad: button names, a direction, a combination and a raw code");
    check(pad("{\"button\":\"b\"}").status == 200, "one button as button");
    const size_t padBefore = keys->padSent.size();
    check(pad("{\"buttons\":[\"x\"]}").status == 400 && has(pad("{\"buttons\":[\"x\"]}").body, "has no button"), "a button this pad does not have: 400");
    check(pad("{\"buttons\":[\"turbo\"]}").status == 400 && pad("{\"buttons\":[\"0x999\"]}").status == 400 && pad("{\"keys\":[\"a\"]}").status == 400 && pad("{}").status == 400, "an unknown name, a raw code out of range, keys on a pad, nothing: 400");
    check(pad("{\"buttons\":[\"a\"]}", "nope").status == 404, "an unknown controller: 404");
    check(keys->padSent.size() == padBefore, "refused presses send nothing");
    check(post("{\"buttons\":[\"a\"]}").status == 400, "the keyboard takes keys, not buttons");
    keys->fail = true;
    check(pad("{\"buttons\":[\"a\"]}").status == 502, "a failed pad send: 502");
    keys->fail = false;
    config.allowControl = false;
    a.setConfig(config);
    check(pad("{\"buttons\":[\"a\"]}").status == 403, "a pad press needs Allow control");
}

struct FakeCuration : api::CurationStore {
    bool on = true;
    int forgotten = 0;
    int located = 0;
    bool state(api::CurationState &out) override {
        out.fingerprints = 3;
        out.files = 4;
        api::CurationItem item;
        item.entryId = "0123456789abcdef";
        item.fileId = 7;
        item.system = "SNES";
        item.title = "Alpha";
        item.path = "/games/SNES/Alpha.sfc";
        item.state = "proposal";
        item.userData = true;
        item.candidates = {{"/games/SNES/b/Alpha.sfc", "looks alike"}};
        out.items = {item};
        return on;
    }
    bool targets(const std::string &entryId, const std::string &, long, std::vector<api::CurationTarget> &out) override {
        out = {{"/games/SNES/b/Alpha.sfc", "Alpha", false}};
        return entryId == "0123456789abcdef";
    }
    api::LocateResult locate(const std::string &, long long fileId, const std::string &, bool dryRun) override {
        if (fileId != 7) return api::LocateResult::NoSuchFile;
        if (!dryRun) ++located;
        return api::LocateResult::Done;
    }

    api::CurationResult next = api::CurationResult::Done;   // what the writes answer
    std::string asked;                                      // the last write, in words
    static api::CurationEntry one(const std::string &id, const std::string &title) {
        api::CurationEntry entry;
        entry.entryId = id;
        entry.system = "SNES";
        entry.title = title;
        entry.rev = 2;
        entry.titles = {{title, "scan", "us"}};
        entry.files = {{7, "/games/SNES/a/" + title + ".sfc", "us", "", "ok", 0, true}};
        return entry;
    }
    api::CurationResult wrote(const std::string &what, const api::CurationChange &change, api::CurationOutcome &out) {
        asked = what + (change.dryRun ? " dry" : "") + " rev " + std::to_string(change.rev) + "/" + std::to_string(change.addRev);
        if (next != api::CurationResult::Done) return next;
        out.batch = change.dryRun ? "" : "9";
        out.entry = one("0123456789abcdef", "Alpha");
        return next;
    }
    api::CurationResult entry(const std::string &id, api::CurationEntry &out) override {
        if (!on) return api::CurationResult::Unavailable;
        out = one("0123456789abcdef", "Alpha");
        return id == out.entryId ? api::CurationResult::Done : api::CurationResult::NoSuchEntry;
    }
    api::CurationResult rename(const std::string &id, const std::string &name, const api::CurationChange &change, api::CurationOutcome &out) override {
        return wrote("rename " + id + " '" + name + "'", change, out);
    }
    api::CurationResult reference(const std::string &id, const std::string &source, long platformId, long gameId, const api::CurationChange &change,
                                  api::CurationOutcome &out) override {
        const api::CurationResult result = wrote("ref " + id + " " + source + " " + std::to_string(platformId) + ":" + std::to_string(gameId), change, out);
        if (gameId > 0) out.entry.refs = {{source, platformId, gameId}};
        return result;
    }
    api::CurationResult prefer(const std::string &id, long long file, const api::CurationChange &change, api::CurationOutcome &out) override {
        const api::CurationResult result = wrote("prefer " + id + " " + std::to_string(file), change, out);
        out.entry.files.push_back({8, "/games/SNES/a/Alpha (MSU1).sfc", "us", "", "ok", 0, false});
        out.preferredFile = file;
        return result;
    }
    api::CurationResult merge(const std::string &base, const std::string &add, const api::CurationChange &change, api::CurationOutcome &out) override {
        const api::CurationResult result = wrote("merge " + base + " " + add, change, out);
        out.preferredFile = 7;
        out.droppedPreferred = "/games/SNES/b/Beta.sfc";
        out.listEntriesRemoved = 1;
        return result;
    }
    api::CurationResult split(const std::string &id, const std::vector<long long> &files, const std::string &name, const api::CurationChange &change,
                              api::CurationOutcome &out) override {
        std::string list;
        for (long long file : files) list += std::to_string(file) + ",";
        const api::CurationResult result = wrote("split " + id + " " + list + " '" + name + "'", change, out);
        out.hasOther = true;
        out.other = one("fedcba9876543210", "Beta");
        out.warnings = {"split_folder"};
        return result;
    }
    api::CurationResult edits(const std::string &, long, long, std::vector<api::CurationEdit> &out, long &total) override {
        out = {{"9", "rename", "api", "0123456789abcdef", "", "", "Alpha Two", 100, false},
               {"8", "reference", "api", "0123456789abcdef", "", "", "75:120704", 90, false},
               {"7", "preferred", "api", "0123456789abcdef", "", "", "/games/SNES/a/Alpha.sfc", 80, false}};
        total = 3;
        return on ? api::CurationResult::Done : api::CurationResult::Unavailable;
    }
    static api::CurationFolders nes() { return {"NES", 10, 0, {}, {{"Europe", "", 4}, {"US - A-F", "", 5}}}; }
    api::CurationResult folders(std::vector<api::CurationFolders> &out) override {
        out = {nes()};
        return on ? api::CurationResult::Done : api::CurationResult::Unavailable;
    }
    api::CurationResult setFolders(const std::string &system, const std::vector<std::string> &hide, const std::vector<std::string> &show, bool dryRun,
                                   api::CurationFolders &out, std::string &unknown) override {
        asked = "folders " + system + " +" + (hide.empty() ? "" : hide[0]) + " -" + (show.empty() ? "" : show[0]) + (dryRun ? " dry" : "");
        if (!hide.empty() && hide[0] == "Nowhere") { unknown = hide[0]; return api::CurationResult::NoSuchFile; }
        out = nes();
        out.hidden = hide;
        return api::CurationResult::Done;
    }
    api::CurationResult undo(const std::string &batch, const api::CurationChange &change, api::CurationOutcome &out) override {
        return wrote("undo " + batch, change, out);
    }
    api::CurationResult suggestions(std::vector<api::CurationSuggestion> &out) override {
        api::CurationSuggestion merge{"m-1-2", "merge", "spelling", "SNES", false, true, false, {{"1", "Mega Man X", 0, {{7, "a.sfc"}}}, {"2", "Megaman X", 0, {}}}, {}};
        api::CurationSuggestion split{"s-3-x", "split", "publishers", "NES", false, false, false, {{"3", "Lode Runner", 1, {{8, "b.nes"}}}},
                                      {{"Artis", {8}, "Lode Runner (Artis)"}}};
        api::CurationSuggestion gone{"m-4-5", "merge", "article", "SNES", true, false, false, {{"4", "Old", 0, {}}}, {}};
        api::CurationSuggestion hidden{"m-6-7", "merge", "spelling", "Gameboy", false, false, true, {{"6", "Hidden", 0, {}}}, {}};
        out = {merge, split, gone, hidden};
        return on ? api::CurationResult::Done : api::CurationResult::Unavailable;
    }
    api::ForgetResult forget(const std::string &id, long long file, bool dryRun, api::CurationForgotten &out) override {
        if (id != "0123456789abcdef" || file != 7) return api::ForgetResult::NoSuchFile;
        if (!dryRun) ++forgotten;
        out.gameRemoved = true;
        out.listEntries = 2;
        return api::ForgetResult::Done;
    }
    api::CurationResult dismiss(const std::string &id, bool dismissed) override {
        asked = "dismiss " + id + (dismissed ? " yes" : " no");
        return id == "m-1-2" ? api::CurationResult::Done : api::CurationResult::NoSuchEntry;
    }
};

void curationChecks() {
    api::ApiSettings settings;
    int changed = 0;
    settings.onDataChanged = [&] { ++changed; };
    auto curation = std::make_shared<FakeCuration>();
    api::Api a(settings, std::make_shared<FakeStatus>(), std::make_shared<FakeLibrary>(), nullptr, nullptr);
    a.setCuration(curation);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.mcp = true;
    a.setConfig(config);
    api::Response r = a.handle(get("/api/v1/library/curation", "K7M29QXA"));
    check(r.status == 200 && r.body.find("\"state\":\"proposal\"") != std::string::npos && r.body.find("\"taken\":3") != std::string::npos, "curation: the lost games and the fingerprints");
    r = a.handle(getq("/api/v1/library/curation", {{"state", "missing"}}));
    check(r.status == 200 && r.body.find("\"total\":0") != std::string::npos, "curation: filtered by state");
    check(a.handle(getq("/api/v1/library/curation", {{"state", "gone"}})).status == 400, "curation: an unknown state is refused");
    check(a.handle(get("/api/v1/library/curation/0123456789abcdef/targets", "K7M29QXA")).status == 200, "curation: targets");
    check(a.handle(get("/api/v1/library/curation/nothing/targets", "K7M29QXA")).status == 404, "curation: targets of an unknown entry");
    api::Request post = get("/api/v1/library/curation/0123456789abcdef/locate", "K7M29QXA");
    post.method = "POST";
    post.body = "{\"fileId\":7,\"path\":\"/games/SNES/b/Alpha.sfc\"}";
    check(a.handle(post).status == 403 && curation->located == 0, "curation: locate needs Allow control");
    config.allowControl = true;
    a.setConfig(config);
    check(a.handle(post).status == 200 && curation->located == 1 && changed == 1, "curation: locate, and the GUI is told");
    post.body = "{\"fileId\":7,\"path\":\"x\",\"dryRun\":true}";
    check(a.handle(post).status == 200 && curation->located == 1 && changed == 1, "curation: a dry run changes nothing");
    post.body = "{\"fileId\":8,\"path\":\"x\"}";
    check(a.handle(post).status == 404, "curation: an unknown file");
    post.body = "{}";
    check(a.handle(post).status == 400, "curation: a body without file and path");
    api::Request drop = get("/api/v1/library/curation/0123456789abcdef/forget", "K7M29QXA");
    drop.method = "POST";
    drop.body = "{\"fileId\":7,\"dryRun\":true}";
    changed = 0;
    api::Response gone = a.handle(drop);
    check(gone.status == 200 && gone.body.find("\"listEntriesRemoved\":2") != std::string::npos && curation->forgotten == 0 && changed == 0, "curation: forget, a dry run says what goes");
    drop.body = "{\"fileId\":7}";
    check(a.handle(drop).status == 200 && curation->forgotten == 1 && changed == 1, "curation: forget, and the GUI is told");
    drop.body = "{\"fileId\":8}";
    check(a.handle(drop).status == 404, "curation: forget an unknown file");
    config.allowControl = false;
    a.setConfig(config);
    check(a.handle(drop).status == 403, "curation: forget needs Allow control");
    config.allowControl = true;
    a.setConfig(config);
    api::Request m = get("/mcp", "K7M29QXA");
    m.method = "POST";
    m.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"locate_game\",\"arguments\":{\"entryId\":\"0123456789abcdef\",\"fileId\":7,\"path\":\"/games/SNES/b/Alpha.sfc\",\"dryRun\":true}}}";
    r = a.handle(m);
    check(r.status == 200 && r.body.find("dryRun") != std::string::npos && r.body.find("\"isError\":false") != std::string::npos, "curation: over MCP");
    // ---- one game: read, rename, merge, split, the log and undo
    const std::string one = "/api/v1/library/curation/0123456789abcdef";
    const auto send = [&](const std::string &method, const std::string &path, const std::string &body) {
        api::Request request = get(path, "K7M29QXA");
        request.method = method;
        request.body = body;
        return a.handle(request);
    };
    const auto has = [](const api::Response &answer, const std::string &text) { return answer.body.find(text) != std::string::npos; };
    r = send("GET", one, "");
    check(r.status == 200 && has(r, "\"uid\":\"snes.g0123456789abcdef\"") && has(r, "\"name\":null") && has(r, "\"fileName\":\"Alpha.sfc\"") &&
              has(r, "\"folder\":\"a\"") && !has(r, "/games/SNES"),
          "curation: one game, its files without their paths");
    check(send("GET", "/api/v1/library/curation/none", "").status == 404 && send("POST", one, "").status == 405, "curation: an unknown game, a wrong method");
    const int before = changed;
    r = send("PATCH", one, "{\"name\":\"Alpha Two\",\"rev\":2}");
    check(r.status == 200 && curation->asked == "rename 0123456789abcdef 'Alpha Two' rev 2/-1" && has(r, "\"batchId\":\"9\"") && changed == before + 1,
          "curation: rename, and the GUI is told");
    r = send("PATCH", one, "{\"name\":null,\"dryRun\":true}");
    check(r.status == 200 && curation->asked == "rename 0123456789abcdef '' dry rev -1/-1" && has(r, "\"batchId\":null") && changed == before + 1,
          "curation: a dry run of a reset");
    check(send("PATCH", one, "{}").status == 400 && send("PATCH", one, "{\"name\":5}").status == 400 &&
              send("PATCH", one, "{\"name\":\"A\",\"rev\":\"2\"}").status == 400 && send("PATCH", one, "[]").status == 400,
          "curation: a rename without a name, or with something else, is refused");
    r = send("PATCH", one, "{\"preferredFile\":7,\"rev\":2}");
    check(r.status == 200 && curation->asked == "prefer 0123456789abcdef 7 rev 2/-1" && has(r, "\"preferredFileId\":7") && has(r, "\"msu_first\"") &&
              !has(r, "file_missing") && !has(r, "\"dropped\""),
          "curation: a preferred version, with the warning that an MSU-1 version goes first");
    r = send("PATCH", one, "{\"preferredFile\":null,\"dryRun\":true}");
    check(r.status == 200 && curation->asked == "prefer 0123456789abcdef 0 dry rev -1/-1" && has(r, "\"preferredFileId\":null") && has(r, "\"warnings\":[]"),
          "curation: and no choice again");
    check(send("PATCH", one, "{\"preferredFile\":0}").status == 400 && send("PATCH", one, "{\"preferredFile\":\"7\"}").status == 400 &&
              send("PATCH", one, "{\"preferredFile\":7,\"name\":\"A\"}").status == 400,
          "curation: a preferred version that is no fileId, or together with a name, is refused");
    r = send("POST", one + "/merge", "{\"add\":\"fedcba9876543210\",\"rev\":2,\"addRev\":1}");
    check(r.status == 200 && curation->asked == "merge 0123456789abcdef fedcba9876543210 rev 2/1" && has(r, "\"preferredFileId\":7") &&
              has(r, "\"preferredFileName\":\"Beta.sfc\"") && has(r, "\"listEntriesRemoved\":1"),
          "curation: merge");
    check(send("POST", one + "/merge", "{}").status == 400 && send("POST", one + "/split", "{\"fileIds\":[]}").status == 400 &&
              send("POST", one + "/split", "{\"fileIds\":[1.5]}").status == 400,
          "curation: a merge or split without its files is refused");
    r = send("POST", one + "/split", "{\"fileIds\":[7,8],\"name\":\"Beta\"}");
    check(r.status == 200 && curation->asked == "split 0123456789abcdef 7,8, 'Beta' rev -1/-1" && has(r, "\"newEntry\"") && has(r, "split_folder"),
          "curation: split");
    r = a.handle(getq("/api/v1/library/curation/edits", {{"entryId", "0123456789abcdef"}}));
    check(r.status == 200 && has(r, "\"after\":\"Alpha Two\"") && has(r, "\"after\":\"75:120704\"") && has(r, "\"after\":\"Alpha.sfc\"") &&
              !has(r, "/games/SNES") && has(r, "\"total\":3"),
          "curation: the changes made");
    r = send("POST", "/api/v1/library/curation/edits/9/undo", "");
    check(r.status == 200 && curation->asked == "undo 9 rev -1/-1", "curation: undo, without a body");
    const std::vector<std::pair<api::CurationResult, std::string>> refusals = {
        {api::CurationResult::Stale, "stale"},           {api::CurationResult::SameEntry, "same_entry"},
        {api::CurationResult::OtherSystem, "other_system"}, {api::CurationResult::NothingLeft, "nothing_left"},
        {api::CurationResult::AlreadyUndone, "already_undone"}, {api::CurationResult::ChangedSince, "changed_since"}};
    bool coded = true;
    for (const auto &refusal : refusals) {
        curation->next = refusal.first;
        r = send("POST", one + "/merge", "{\"add\":\"fedcba9876543210\"}");
        coded = coded && r.status == 409 && has(r, "\"code\":\"" + refusal.second + "\"");
    }
    check(coded, "curation: each refusal with its code");
    curation->next = api::CurationResult::BadName;
    check(send("PATCH", one, "{\"name\":\"x\"}").status == 400, "curation: a name that is not allowed");
    curation->next = api::CurationResult::Done;

    // ---- suggestions
    const std::string suggestions = "/api/v1/library/curation/suggestions";
    r = send("GET", suggestions, "");
    check(r.status == 200 && has(r, "\"total\":2") && has(r, "\"both_msu\"") && has(r, "\"suggestedName\":\"Lode Runner (Artis)\"") && !has(r, "Hidden") &&
              !has(r, "\"Old\""),
          "curation: suggestions, without the dismissed and the hidden systems");
    r = a.handle(getq(suggestions, {{"kind", "split"}}));
    check(r.status == 200 && has(r, "\"total\":1") && !has(r, "Mega Man"), "curation: one kind of suggestion");
    check(has(a.handle(getq(suggestions, {{"dismissed", "true"}})), "\"Old\"") && has(a.handle(getq(suggestions, {{"system", "gameboy"}})), "Hidden"),
          "curation: the dismissed ones, and a hidden system when it is named");
    check(a.handle(getq(suggestions, {{"kind", "both"}})).status == 400 && send("POST", suggestions, "").status == 405, "curation: an unknown kind, a wrong method");
    r = send("POST", suggestions + "/m-1-2/dismiss", "");
    check(r.status == 200 && curation->asked == "dismiss m-1-2 yes", "curation: a suggestion is dismissed");
    check(send("POST", suggestions + "/m-1-2/dismiss", "{\"dismissed\":false}").status == 200 && curation->asked == "dismiss m-1-2 no" &&
              send("POST", suggestions + "/nope/dismiss", "").status == 404,
          "curation: brought back; an unknown one");

    // ---- the same over MCP
    const auto tool = [&](const std::string &name, const std::string &arguments) {
        return send("POST", "/mcp", "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"" + name + "\",\"arguments\":" + arguments + "}}");
    };
    const auto ok = [&](const api::Response &answer) { return answer.status == 200 && has(answer, "\"isError\":false"); };
    const std::string entry = "\"entryId\":\"0123456789abcdef\"";
    r = send("POST", "/mcp", "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}");
    bool listed = true;
    for (const char *name : {"set_preferred_version", "get_game_curation", "set_game_fields", "merge_games", "split_game", "list_edits", "undo_changes"})
        listed = listed && has(r, std::string("\"name\":\"") + name + "\"");
    check(listed, "curation: the MCP tools are listed");
    check(ok(tool("get_game_curation", "{" + entry + "}")), "curation: MCP reads one game");
    r = tool("set_game_fields", "{" + entry + ",\"name\":\"Alpha Two\",\"rev\":2}");
    check(ok(r) && curation->asked == "rename 0123456789abcdef 'Alpha Two' rev 2/-1", "curation: MCP renames");
    r = tool("set_preferred_version", "{" + entry + ",\"preferredFile\":7,\"rev\":2}");
    check(ok(r) && curation->asked == "prefer 0123456789abcdef 7 rev 2/-1", "curation: MCP chooses a version");
    r = tool("set_preferred_version", "{" + entry + ",\"preferredFile\":null}");
    check(ok(r) && curation->asked == "prefer 0123456789abcdef 0 rev -1/-1", "curation: MCP takes the choice away");
    r = tool("merge_games", "{" + entry + ",\"add\":\"fedcba9876543210\",\"dryRun\":true}");
    check(ok(r) && curation->asked == "merge 0123456789abcdef fedcba9876543210 dry rev -1/-1", "curation: MCP merges, as a dry run");
    r = tool("split_game", "{" + entry + ",\"fileIds\":[7],\"name\":\"Beta\"}");
    check(ok(r) && curation->asked == "split 0123456789abcdef 7, 'Beta' rev -1/-1", "curation: MCP splits");
    check(ok(tool("list_edits", "{" + entry + "}")), "curation: MCP lists the changes");
    r = tool("list_suggestions", "{\"kind\":\"merge\"}");
    check(ok(r) && has(r, "Megaman X") && ok(tool("dismiss_suggestion", "{\"suggestionId\":\"m-1-2\"}")) && curation->asked == "dismiss m-1-2 yes",
          "curation: MCP lists and dismisses suggestions");
    r = tool("undo_changes", "{\"batchId\":\"9\"}");
    check(ok(r) && curation->asked == "undo 9 rev -1/-1", "curation: MCP takes a change back");
    curation->next = api::CurationResult::Stale;
    r = tool("merge_games", "{" + entry + ",\"add\":\"fedcba9876543210\"}");
    check(has(r, "\"isError\":true") && has(r, "changed in the meantime"), "curation: MCP says why it was refused");
    curation->next = api::CurationResult::Done;

    const std::string ref = one + "/refs/screenscraper";
    const std::string page = "https://www.screenscraper.fr/gameinfos.php?plateforme=75&gameid=120704";
    r = send("PUT", ref, "{\"url\":\"" + page + "\"}");
    check(r.status == 200 && curation->asked == "ref 0123456789abcdef screenscraper 75:120704 rev -1/-1" && has(r, "\"platformId\":75") &&
              has(r, "\"gameId\":120704") && has(r, "plateforme=75&gameid=120704"),
          "curation: a reference from the page's address");
    check(send("PUT", ref, "{\"platformId\":3,\"gameId\":9,\"rev\":2}").status == 200 && curation->asked == "ref 0123456789abcdef screenscraper 3:9 rev 2/-1",
          "curation: a reference from two numbers");
    check(send("PUT", ref, "{\"url\":\"https://www.screenscraper.fr/gameinfos.php?gameid=120704\"}").status == 400 &&
              send("PUT", ref, "{\"url\":\"https://example.com/?plateforme=75&gameid=1\"}").status == 400 &&
              send("PUT", ref, "{\"gameId\":9}").status == 400 && send("PUT", one + "/refs/other", "{\"gameId\":9}").status == 404 &&
              send("POST", ref, "{}").status == 405,
          "curation: a reference needs both numbers and a known source");
    check(send("DELETE", ref, "").status == 200 && curation->asked == "ref 0123456789abcdef screenscraper 0:0 rev -1/-1", "curation: a reference taken away");
    r = tool("set_game_reference", "{" + entry + ",\"url\":\"" + page + "\"}");
    check(ok(r) && curation->asked == "ref 0123456789abcdef screenscraper 75:120704 rev -1/-1" && ok(tool("remove_game_reference", "{" + entry + "}")) &&
              curation->asked == "ref 0123456789abcdef screenscraper 0:0 rev -1/-1",
          "curation: MCP sets and removes a reference");

    const std::string tgdb = one + "/refs/thegamesdb";
    check(send("PUT", tgdb, "{\"gameId\":9}").status == 200 && curation->asked == "ref 0123456789abcdef thegamesdb 0:9 rev -1/-1",
          "curation: a TheGamesDB reference is one number");
    check(send("PUT", ref, "{\"none\":true}").status == 200 && curation->asked == "ref 0123456789abcdef screenscraper 0:-1 rev -1/-1" &&
              send("PUT", tgdb, "{\"none\":false}").status == 400,
          "curation: a source that does not have the game");
    check(ok(tool("set_game_reference", "{" + entry + ",\"source\":\"thegamesdb\",\"none\":true}")) &&
              curation->asked == "ref 0123456789abcdef thegamesdb 0:-1 rev -1/-1",
          "curation: MCP names the source of a reference");

    const std::string folders = "/api/v1/library/hidden-folders", nes = folders + "/nes";
    r = send("GET", nes, "");
    check(r.status == 200 && has(r, "\"path\":\"US - A-F\"") && has(r, "\"hiddenBy\":null") && send("GET", folders, "").status == 200 &&
              send("GET", folders + "/nothing", "").status == 404 && send("POST", nes, "{}").status == 405,
          "folders: a system's folders are listed");
    r = send("PUT", nes, "{\"hide\":[\"Europe\"],\"dryRun\":true}");
    check(r.status == 200 && curation->asked == "folders NES +Europe - dry" && has(r, "\"dryRun\":true"), "folders: a dry run");
    curation->asked.clear();
    check(send("PUT", nes, "{}").status == 400 && send("PUT", nes, "{\"hide\":\"Europe\"}").status == 400 && send("PUT", nes, "{\"hide\":[\"\"]}").status == 400 &&
              curation->asked.empty() && send("PUT", nes, "{\"hide\":[\"Nowhere\"]}").status == 404,
          "folders: what is not valid is refused");
    r = tool("set_hidden_folders", "{\"system\":\"nes\",\"show\":[\"Europe\"]}");
    check(ok(r) && curation->asked == "folders NES + -Europe" && ok(tool("list_system_folders", "{\"system\":\"nes\"}")) && ok(tool("list_hidden_folders", "{}")),
          "folders: over MCP");

    config.allowControl = false;
    a.setConfig(config);
    check(send("PUT", nes, "{\"hide\":[\"Europe\"]}").status == 403, "folders: changing needs Allow control");
    check(send("PUT", ref, "{\"platformId\":3,\"gameId\":9}").status == 403, "curation: a reference needs Allow control");
    check(send("POST", suggestions + "/m-1-2/dismiss", "").status == 403, "curation: dismissing needs Allow control");
    check(ok(tool("get_game_curation", "{" + entry + "}")) && has(tool("set_game_fields", "{" + entry + ",\"name\":\"x\"}"), "\"isError\":true"),
          "curation: over MCP too, changing needs Allow control");
    check(send("GET", one, "").status == 200 && send("PATCH", one, "{\"name\":\"x\"}").status == 403 &&
              send("POST", one + "/merge", "{\"add\":\"b\",\"dryRun\":true}").status == 403,
          "curation: reading needs no Allow control, changing does");

    curation->on = false;
    check(a.handle(get("/api/v1/library/curation", "K7M29QXA")).status == 409 && send("GET", one, "").status == 409, "curation: without the database");
}

// Fetching one game's data at once: the service checks and hands over, the GUI does the work and writes where it stands.
void refreshChecks() {
    char templ[] = "/tmp/refresh-XXXXXX";
    const std::string dir = mkdtemp(templ);
    api::ApiSettings settings;
    settings.stageDir = dir;
    auto status = std::make_shared<FakeStatus>();
    auto gui = std::make_shared<FakeGui>();
    auto curation = std::make_shared<FakeCuration>();
    api::Api a(settings, status, std::make_shared<FakeLibrary>(), nullptr, nullptr);
    a.setCuration(curation);
    a.setGui(gui);
    api::ApiConfig config;
    config.token = "K7M29QXA";
    config.mcp = true;
    config.allowControl = true;
    a.setConfig(config);
    const std::string path = "/api/v1/library/curation/0123456789abcdef/refresh";
    auto send = [&](const char *method, const std::string &body) {
        api::Request request = get(path, "K7M29QXA");
        request.method = method;
        request.body = body;
        return a.handle(request);
    };
    auto has = [](const api::Response &r, const std::string &text) { return r.body.find(text) != std::string::npos; };

    api::Response r = send("POST", "");
    check(r.status == 200 && gui->lastOp == "refresh.start" &&
              gui->lastArgs.find("\"data\":[\"info\",\"video\",\"cover\",\"screenshots\"]") != std::string::npos &&
              gui->lastArgs.find("\"replaceCover\":false") != std::string::npos,
          "refresh: without a body everything is asked, the cover stays");
    r = send("POST", "{\"data\":[\"cover\"],\"replaceCover\":true,\"sources\":[\"screenscraper\"]}");
    check(r.status == 200 && gui->lastArgs.find("\"data\":[\"cover\"]") != std::string::npos && gui->lastArgs.find("\"replaceCover\":true") != std::string::npos,
          "refresh: one kind of data");
    gui->lastOp.clear();
    check(send("POST", "{\"data\":[\"manual\"]}").status == 400 && send("POST", "{\"data\":[]}").status == 400 &&
              send("POST", "{\"sources\":[\"thegamesdb\"]}").status == 400 && send("POST", "{\"dryRun\":1}").status == 400 &&
              send("PUT", "{}").status == 405 && gui->lastOp.empty(),
          "refresh: what is not valid does not reach the GUI");

    check(has(send("GET", ""), "\"phase\":\"idle\""), "refresh: nothing yet");
    api::writeRefreshState(dir, "0123456789abcdef", "{\"phase\":\"running\",\"results\":[]}");
    status->snapshot.guiShowing = false;
    check(has(send("GET", ""), "\"phase\":\"running\""), "refresh: its state is read while a game runs");
    r = send("POST", "");
    check(r.status == 409 && has(r, "gui_not_showing"), "refresh: not while a game runs");
    status->snapshot.guiShowing = true;
    { std::ofstream(dir + "/refresh-0123456789abcdef") << "999999999\n{\"phase\":\"running\",\"results\":[]}\n"; }
    check(has(send("GET", ""), "\"phase\":\"failed\""), "refresh: a GUI that ended does not leave it running");

    api::Request call = get("/mcp", "K7M29QXA");
    call.method = "POST";
    call.body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"refresh_game\",\"arguments\":{\"entryId\":\"0123456789abcdef\",\"data\":[\"info\"]}}}";
    check(!has(a.handle(call), "\"isError\":true") && gui->lastArgs.find("\"data\":[\"info\"]") != std::string::npos, "refresh: over MCP");

    const std::string search = "/api/v1/library/curation/0123456789abcdef/matches";
    auto ask = [&](const char *method, const std::string &body) {
        api::Request request = get(search, "K7M29QXA");
        request.method = method;
        request.body = body;
        return a.handle(request);
    };
    r = ask("POST", "{\"source\":\"thegamesdb\",\"q\":\"Alpha\",\"platform\":\"any\"}");
    check(r.status == 200 && gui->lastOp == "matches.start" && gui->lastArgs.find("\"query\":\"Alpha\"") != std::string::npos &&
              gui->lastArgs.find("\"anyPlatform\":true") != std::string::npos,
          "matches: a search is handed to the GUI");
    gui->lastOp.clear();
    check(ask("POST", "{}").status == 400 && ask("POST", "{\"source\":\"launchbox\"}").status == 400 &&
              ask("POST", "{\"source\":\"screenscraper\",\"platform\":\"snes\"}").status == 400 && ask("PUT", "{}").status == 405 && gui->lastOp.empty(),
          "matches: what is not valid does not reach the GUI");
    check(has(ask("GET", ""), "\"phase\":\"idle\""), "matches: nothing yet");
    api::writeMatchState(dir, "0123456789abcdef", "{\"phase\":\"done\",\"results\":[]}");
    check(has(ask("GET", ""), "\"phase\":\"done\""), "matches: the result is read");
    std::remove((dir + "/matches-0123456789abcdef").c_str());

    config.allowControl = false;
    a.setConfig(config);
    check(send("POST", "").status == 403 && send("GET", "").status == 200, "refresh: starting needs Allow control, reading does not");
    config.allowControl = true;
    a.setConfig(config);
    status->snapshot.kiosk = true;
    check(send("POST", "").status == 403, "refresh: refused in Kiosk mode");
    status->snapshot.kiosk = false;
    curation->on = false;
    check(send("POST", "").status == 409 && send("GET", "").status == 409, "refresh: without the database");
    std::remove((dir + "/refresh-0123456789abcdef").c_str());
    rmdir(dir.c_str());
}

// Ids from what the database says a ROM is, and the older ids of the path still accepted.
void idChecks() {
    const std::string path = "/media/fat/games/NES/Game.nes";
    const std::string byPath = api::gameIdOf(path), versionByPath = api::versionIdOf(path);
    api::setIdSource([&](const std::string &asked) { return asked == path ? api::FileIds{"0123456789abcdef", "40976-1a2b3c4d"} : api::FileIds(); });
    check(api::gameIdOf(path) == "g0123456789abcdef" && api::versionIdOf(path) == "v40976-1a2b3c4d", "ids: the game and the ROM, not the path");
    check(api::isGameId(path, "g0123456789abcdef") && api::isGameId(path, byPath) && api::isVersionId(path, versionByPath) &&
          !api::isGameId(path, "g0000"), "ids: a call with an older id still finds the file");
    check(api::gameIdOf(path + ".other") != "g0123456789abcdef", "ids: a file the database does not know keeps the id of its path");
    api::setIdSource(nullptr);
}

int main() {
    idChecks();
    tokenChecks();
    configChecks();
    jsonChecks();
    limiterChecks();
    hostChecks();
    apiChecks();
    libraryChecks();
    helpChecks();
    mcpChecks();
    playChecks();
    controllerChecks();
    playlistChecks();
    curationChecks();
    refreshChecks();
    misterChecks();
    guiCallChecks();
    discChecks();
    arcadeAndPlaylistRandomChecks();
    iconChecks();
    hashChecks();
    installChecks();
    iniChecks();
    backupChecks();
    deviceStatusChecks();
    std::printf("\n%s\n", failures ? "SOME CHECKS FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
