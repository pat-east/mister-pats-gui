// Where the box art run puts covers: next to the games, or in mister-pat on the SD card (Settings -> Library -> Save covers on the SD card),
// and that a cover in the other place is found and not fetched again. On scratch folders, with a script in the place of curl: no network.
//
// Build and run:  make -C tests

#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "ArtworkIndex.h"
#include "GameDatabase.h"
#include "GameFolders.h"
#include "GameLibrary.h"
#include "Image.h"
#include "MediaScraper.h"
#include "ScreenScraperService.h"
#include "TheGamesDBClient.h"
#include "db/Cache.h"

// The two web services are not asked here.
void ScreenScraperService::request(const Request &) {}
void ScreenScraperService::cancel() {}
ScreenScraperService::Snapshot ScreenScraperService::snapshot() const { return Snapshot(); }
std::string TheGamesDBClient::apiKey() const { return std::string(); }

namespace {

int failures = 0;
void check(bool ok, const char *what) {
    std::printf("%-82s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}

bool exists(const std::string &path) { return access(path.c_str(), F_OK) == 0; }
void touch(const std::string &path) {
    gamefolders::makeDirectories(path.substr(0, path.find_last_of('/')));
    std::ofstream(path) << "x";
}
std::set<std::string> namesIn(const std::string &directory) {
    std::set<std::string> out;
    if (DIR *d = opendir(directory.c_str())) {
        while (dirent *entry = readdir(d)) if (entry->d_name[0] != '.') out.insert(entry->d_name);
        closedir(d);
    }
    return out;
}

GameSystem snes(const std::string &games) {
    GameSystem system;
    system.name = system.dbKey = "SNES";
    system.romDirs = {games};
    return system;
}

struct Result { bool done; size_t fetched; };   // `fetched`: pictures asked of the server

Result run(const std::string &base, const std::string &card, const std::vector<std::string> &games, bool reload = false) {
    const std::string key = "SNES";
    GameDatabase database(base + "/db");
    database.setMountPoints({card});
    DatabaseSystem system;
    system.key = system.name = key;
    system.dir = card + "/games/" + key;
    bool ok = database.beginWrite({card}) && database.writeSystem(system, games) && database.beginFinish();
    while (ok && database.finishStep()) {}
    ok = ok && database.finishCommit() && database.load();
    gamefolders::lookForCardCovers();
    ArtworkIndex::instance().clear();
    ArtworkIndex::instance().build({card + "/games/" + key + "/media", gamefolders::cardMediaDir(key)}, false);
    unlink((base + "/asked").c_str());
    MediaScraper scraper;
    MediaScraper::Options options;
    options.boxart = true;
    options.backgrounds = false;
    options.reload = reload;
    options.missesFile = base + "/misses.txt";
    options.launchBoxDir.clear();
    if (ok) scraper.start(database, options, {});
    for (int guard = 0; scraper.running() && guard < 100000; ++guard) scraper.step();
    size_t asked = 0;
    std::ifstream log(base + "/asked");
    for (std::string line; std::getline(log, line);) ++asked;
    return {ok && scraper.state() == MediaScraper::State::Done, asked};
}

}  // namespace

int main() {
    char scratch[] = "/tmp/card-covers-XXXXXX";
    if (!mkdtemp(scratch)) return 1;
    const std::string base = scratch, card = base + "/card", games = card + "/games/SNES", beside = games + "/media";
    const std::string onCard = base + "/pat/media";
    gamefolders::detail::mirrorRoot() = onCard;
    db::cache::setFile(base + "/cache.db");

    // curl: a listing with every game of the test, and one picture for all of them. Each picture asked for is noted.
    const auto picture = std::make_shared<Image>(64, 90);
    check(picture->saveJpeg(base + "/cover.jpg"), "the test's picture");
    gamefolders::makeDirectories(base + "/bin");
    {
        std::ofstream script(base + "/bin/curl");
        script << "#!/bin/sh\nfor a in \"$@\"; do case \"$last\" in -o|--output) out=$a;; esac; case \"$a\" in http*) url=$a;; esac; last=$a; done\n"
               << "case \"$url\" in\n  *.png) echo \"$url\" >> '" << base << "/asked'; cp '" << base << "/cover.jpg' \"$out\";;\n"
               << "  *) for g in Own Prepared Deep Missing Later 'Region%20(World)' 'Card%20(World)'; do echo \"<a href=\\\"$g.png\\\">\"; done > \"$out\";;\nesac\n";
    }
    chmod((base + "/bin/curl").c_str(), 0755);
    setenv("PATH", (base + "/bin:" + std::getenv("PATH")).c_str(), 1);

    std::vector<std::string> list;
    for (const char *name : {"Own.sfc", "Prepared.sfc", "Sort/Deep.sfc", "Missing.sfc"}) {
        list.push_back(games + "/" + name);
        touch(list.back());
    }
    gamefolders::makeDirectories(beside);
    picture->saveJpeg(beside + "/Own.jpg");         // the user's own cover
    picture->saveJpeg(beside + "/Deep.jpg");        // a game in a folder of its own: its cover is in the system's media folder
    MediaScraper::storeCover(picture, beside + "/Prepared");   // from an earlier run
    const std::set<std::string> before = namesIn(beside);

    // ---- on
    gamefolders::setCoversOnCard(true);
    Result r = run(base, card, list);
    check(r.done && r.fetched == 1, "on: only the missing cover is fetched");
    check(namesIn(beside) == before && namesIn(games + "/Sort").size() == 1, "on: nothing is written to the game folders");
    check(exists(onCard + "/SNES/Missing.jpg") && exists(onCard + "/SNES/Missing-grid.bmp"), "on: the new cover is on the card, in all sizes");
    check(exists(onCard + "/SNES/Own-grid.bmp") && exists(onCard + "/SNES/Deep-grid.bmp"), "on: the sizes of the user's own covers are made on the card");
    check(!exists(onCard + "/SNES/Prepared.jpg"), "on: a cover that has its sizes is used where it is");
    const GameSystem system = snes(games);
    const auto first = [&](const std::string &game) {   // the picture that is shown
        for (const std::string &c : GameLibrary::makeGame(system, games + "/" + game, ArtworkVariant::Grid).boxartCandidates) if (exists(c)) return c;
        return std::string();
    };
    check(first("Missing.sfc") == onCard + "/SNES/Missing-grid.bmp" && first("Prepared.sfc") == beside + "/Prepared-grid.bmp", "on: both places are shown");
    check(GameLibrary::makeGame(system, games + "/New.sfc", ArtworkVariant::Full).boxartCandidates.front() == onCard + "/SNES/New.jpg",
          "on: a cover chosen by hand goes to the card");
    r = run(base, card, list);
    check(r.done && r.fetched == 0, "on: the next run has nothing to do");

    // ---- off again
    gamefolders::setCoversOnCard(false);
    list.push_back(games + "/Later.sfc");
    touch(list.back());
    const std::set<std::string> cardBefore = namesIn(onCard + "/SNES");
    r = run(base, card, list);
    check(r.done && r.fetched == 1 && exists(beside + "/Later.jpg") && namesIn(onCard + "/SNES") == cardBefore, "off: a new cover goes next to the game");
    check(!exists(beside + "/Missing.jpg") && first("Missing.sfc") == onCard + "/SNES/Missing-grid.bmp", "off: the ones on the card are still used");
    check(GameLibrary::makeGame(system, games + "/New.sfc", ArtworkVariant::Full).boxartCandidates.front() == beside + "/New.jpg",
          "off: a cover chosen by hand goes next to the game");

    // ---- "Reload for your region" also asks for covers that are in the other place, and leaves those as they are
    const std::string region = games + "/Region (World).sfc", only = games + "/Card (World).sfc";
    touch(region);
    touch(only);
    MediaScraper::storeCover(picture, beside + "/Region (World)");
    MediaScraper::storeCover(picture, onCard + "/SNES/Card (World)");
    r = run(base, card, {only});
    check(r.done && r.fetched == 0, "off: a cover on the card is not fetched again");
    r = run(base, card, {only}, true);
    check(r.done && r.fetched == 1 && first("Card (World).sfc") == beside + "/Card (World)-grid.bmp" && exists(onCard + "/SNES/Card (World).jpg"),
          "off, reload: the new cover goes next to the game and is shown");
    const std::set<std::string> besideNow = namesIn(beside);
    gamefolders::setCoversOnCard(true);
    r = run(base, card, {region});
    check(r.done && r.fetched == 0, "on: a cover next to the game is not fetched again");
    r = run(base, card, {region, games + "/Own.sfc"}, true);
    check(r.done && r.fetched == 1 && first("Region (World).sfc") == onCard + "/SNES/Region (World)-grid.bmp",
          "on, reload: the new cover goes to the card and is shown; one without a region stays");
    check(namesIn(beside) == besideNow && !exists(beside + "/.previous"), "on, reload: nothing is written to the game folders");
    r = run(base, card, {region}, true);
    check(r.done && exists(onCard + "/SNES/.previous/unknown/Region (World).jpg") && !exists(beside + "/.previous"), "on, reload: a replaced cover is kept on the card");

    // ---- never switched on: the card is not looked at
    gamefolders::detail::mirrorRoot() = base + "/none";
    gamefolders::setCoversOnCard(false);
    bool asked = false;
    for (const std::string &c : GameLibrary::makeGame(system, games + "/New.sfc", ArtworkVariant::Grid).boxartCandidates) asked = asked || c.find("/none/") != std::string::npos;
    check(!asked, "never on: no name on the card is asked for");
    check(gamefolders::cardMediaBase("SNES", "Who? A/B: C") == base + "/none/SNES/Who_ A_B_ C", "a name the SD card does not take is made safe");

    db::cache::setFile("");
    std::system(("rm -rf '" + base + "'").c_str());
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
