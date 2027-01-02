// Host-side checks for the box art fallback: the list of titles without a cover (BoxartMisses) and the parts of the TheGamesDB lookup that need
// no network (matching an entry to a title, picking the front cover). Build and run: make -C tests

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "RegionOrder.h"
#include "ArtworkIndex.h"
#include "BoxartMisses.h"
#include "db/Cache.h"
#include "MiniJson.h"
#include "TheGamesDbBoxart.h"

namespace {
int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
JsonValue parse(const std::string &text) {
    JsonValue v;
    std::string error;
    parseJson(text, v, error);
    return v;
}
}  // namespace

int main() {
    {   // "Reload for your region": which pictures count (CURATION.md, 12.8)
        check(regions::fits("eu", "eu") && regions::fits("wor", "jp") && regions::fits("us,eu", "eu") && regions::fits("fr", "eu") && regions::fits("ca", "us"),
              "a region fits itself, World, a list with it and its countries");
        check(!regions::fits("us", "eu") && !regions::fits("", "eu") && !regions::fits("br", "us"), "another or no region does not");
    }
    // ---- BoxartMisses
    {
        const std::string file = "/tmp/boxart-misses-test.db";
        std::system(("rm -f " + file + "*").c_str());
        db::cache::setFile(file);
        BoxartMisses m;
        m.load();
        check(m.entries().empty(), "a new cache is an empty list");
        const long long now = 1800000000;
        m.noteMiss("PSX", "Einhander (USA)", "/media/usb0/games/PSX/Einhander (USA).cue", "libretro", now);
        m.noteMiss("PSX", "Einhander (USA)", "/media/usb0/games/PSX/Einhander (USA).cue", "thegamesdb", now + 5);
        check(m.entries().size() == 1 && m.entries()[0].tried.size() == 2, "a second source is added to the same game");
        check(m.askedRecently("/media/usb0/games/PSX/Einhander (USA).cue", "thegamesdb", now + 3600), "a source asked an hour ago counts as asked recently");
        check(!m.askedRecently("/media/usb0/games/PSX/Einhander (USA).cue", "thegamesdb", now + 31LL * 24 * 3600), "after 30 days it is asked again");
        check(m.askedRecently("/media/usb0/games/PSX/Einhander (USA).cue", "thegamesdb", now + 3600, 12 * 3600), "a retry still skips what was answered an hour ago");
        check(!m.askedRecently("/media/usb0/games/PSX/Einhander (USA).cue", "thegamesdb", now + 13 * 3600, 12 * 3600), "...but asks again after twelve hours");
        check(!m.askedRecently("/media/usb0/games/PSX/Einhander (USA).cue", "screenscraper", now), "a source never asked is not asked recently");
        check(!m.askedRecently("/x", "libretro", now), "an unknown game was not asked");
        m.noteMiss("Arcade", "Tab\tTitle", "/media/fat/_Arcade/x.mra", "libretro", now);
        check(m.saveIfChanged(), "the list is saved");
        BoxartMisses again;
        again.load();
        check(again.entries().size() == 2, "it reads back");
        check(again.find("/media/usb0/games/PSX/Einhander (USA).cue") && again.find("/media/usb0/games/PSX/Einhander (USA).cue")->tried.at("libretro") == now, "...with the times per source");
        check(again.find("/media/fat/_Arcade/x.mra") && again.find("/media/fat/_Arcade/x.mra")->title == "Tab Title", "...and a tab in a title cannot break the format");
        again.remove("/media/fat/_Arcade/x.mra");
        check(again.entries().size() == 1 && again.pendingChanges() == 1, "a game that got its cover is forgotten");
        BoxartMisses::Entry e;
        check(!BoxartMisses::parseLine("", e) && !BoxartMisses::parseLine("only\ttwo", e), "empty and short entries are dropped");
        db::cache::setFile("");
        std::system(("rm -f " + file + "*").c_str());
    }

    // ---- covers moved away since the list was made
    {
        const std::string dir = "/tmp/artwork-refresh-test";
        std::system(("rm -rf " + dir + " && mkdir -p " + dir + "/a " + dir + "/b && touch " + dir + "/a/One.jpg " + dir + "/a/Two.jpg " + dir + "/b/Three.jpg").c_str());
        ArtworkIndex &index = ArtworkIndex::instance();
        using P = ArtworkIndex::Presence;
        index.build({dir + "/a", dir + "/b"});
        std::system(("rm " + dir + "/a/One.jpg && rm -r " + dir + "/b").c_str());
        check(index.lookup(dir + "/a/One.jpg") == P::Present, "the list goes by what was there");
        index.refresh({dir + "/a", dir + "/b"});
        check(index.lookup(dir + "/a/One.jpg") == P::Absent && index.lookup(dir + "/a/Two.jpg") == P::Present, "read again, a deleted cover is gone");
        check(index.lookup(dir + "/b/Three.jpg") == P::Unknown, "a folder that is gone is asked for at the file system");
        index.clear();
        std::system(("rm -rf " + dir).c_str());
    }

    // ---- TheGamesDB: which entry is the game
    {
        const JsonValue search = parse(R"({"code":200,"status":"Success","remaining_monthly_allowance":912,"data":{"games":[
            {"id":1,"game_title":"Einhander","platform":10,"region_id":4,"alternates":null},
            {"id":2,"game_title":"Einhander","platform":10,"region_id":2},
            {"id":3,"game_title":"Einhander","platform":17,"region_id":2},
            {"id":4,"game_title":"Einhander II","platform":10,"region_id":2},
            {"id":5,"game_title":"Gradius","platform":10,"region_id":2,"alternates":["Einhander"]}]}})");
        const std::vector<std::string> usa = TheGamesDbBoxart::matchingGameIds(search, "10", "Einhander (USA)");
        check(usa.size() == 3 && usa[0] == "2" && usa[1] == "1" && usa[2] == "5", "only the platform's entries of that title; a (USA) title prefers the NTSC-U entry");
        const std::vector<std::string> jp = TheGamesDbBoxart::matchingGameIds(search, "10", "Einhander (Japan)");
        check(!jp.empty() && jp[0] == "1", "a (Japan) title prefers the NTSC-J entry");
        check(TheGamesDbBoxart::matchingGameIds(search, "10", "Einhander 2").empty(), "a similar title is never taken");
        check(TheGamesDbBoxart::remainingAllowance(search) == 912, "the remaining allowance is read");
        const JsonValue subtitle = parse(R"({"data":{"games":[{"id":9,"game_title":"Parodius: Non-Sense Fantasy","platform":6}]}})");
        check(TheGamesDbBoxart::matchingGameIds(subtitle, "6", "Parodius - Non-Sense Fantasy").size() == 1, "punctuation does not matter ('-' against ':')");
        check(TheGamesDbBoxart::matchingGameIds(subtitle, "6", "Parodius - Non-Sense Fantasy (Japan)").size() == 1, "...nor a region tag");
    }

    // ---- TheGamesDB: the front cover
    {
        const JsonValue images = parse(R"({"code":200,"status":"Success","data":{"base_url":{"original":"https://cdn.thegamesdb.net/images/original/"},
            "images":{"2":[{"id":7,"type":"boxart","side":"back","filename":"boxart/back/2-1.jpg"},{"id":8,"type":"boxart","side":"front","filename":"boxart/front/2-1.jpg"}],
                      "1":[{"id":9,"type":"boxart","side":"front","filename":"boxart/front/1-1.jpg"}]}}})");
        std::string base, file;
        check(TheGamesDbBoxart::pickFrontBoxart(images, {"2", "1"}, base, file) && file == "boxart/front/2-1.jpg" && base == "https://cdn.thegamesdb.net/images/original/",
              "the front cover of the first entry that has one");
        check(TheGamesDbBoxart::pickFrontBoxart(images, {"1"}, base, file) && file == "boxart/front/1-1.jpg", "...else the next entry's");
        check(!TheGamesDbBoxart::pickFrontBoxart(images, {"3"}, base, file), "no entry with a front cover: nothing");
        const JsonValue foreign = parse(R"({"data":{"base_url":{"original":"https://evil.example/images/"},"images":{"1":[{"type":"boxart","side":"front","filename":"a.jpg"}]}}})");
        check(!TheGamesDbBoxart::pickFrontBoxart(foreign, {"1"}, base, file), "a base address that is not TheGamesDB's CDN is refused");
        const JsonValue escape = parse(R"({"data":{"base_url":{"original":"https://cdn.thegamesdb.net/images/original/"},"images":{"1":[{"type":"boxart","side":"front","filename":"../x.jpg"}]}}})");
        check(!TheGamesDbBoxart::pickFrontBoxart(escape, {"1"}, base, file), "a file name that climbs out of the folder is refused");
    }

    // ---- TheGamesDB: every front cover, for the picker
    {
        const JsonValue images = parse(R"({"data":{"base_url":{"original":"https://cdn.thegamesdb.net/images/original/","thumb":"https://cdn.thegamesdb.net/images/thumb/"},
            "images":{"2":[{"type":"boxart","side":"back","filename":"boxart/back/2-1.jpg"},{"type":"boxart","side":"front","filename":"boxart/front/2-1.jpg"}],
                      "1":[{"type":"boxart","side":"front","filename":"boxart/front/1-1.jpg"},{"type":"boxart","side":"front","filename":"boxart/front/1 2.jpg"}]}}})");
        std::vector<TheGamesDbBoxart::Cover> out;
        check(TheGamesDbBoxart::listFrontBoxart(images, {"2", "1"}, {{"2", "Majora's Mask"}, {"1", "Majora's Mask (Japan)"}}, out) && out.size() == 3,
              "every front cover of every entry is listed, no back cover");
        check(out.size() == 3 && out[0].url == "https://cdn.thegamesdb.net/images/original/boxart/front/2-1.jpg" &&
              out[0].thumbUrl == "https://cdn.thegamesdb.net/images/thumb/boxart/front/2-1.jpg", "each has the original and the thumbnail address");
        check(out.size() == 3 && out[0].note == "Majora's Mask" && out[1].note == "Majora's Mask (Japan)", "several entries: their titles tell the covers apart");
        check(out.size() == 3 && out[2].url.find("1%202.jpg") != std::string::npos, "a space in a file name is encoded");
        std::vector<TheGamesDbBoxart::Cover> one;
        TheGamesDbBoxart::listFrontBoxart(images, {"2"}, {{"2", "Majora's Mask"}}, one);
        check(one.size() == 1 && one[0].note.empty(), "one entry: no note");
        std::vector<TheGamesDbBoxart::Cover> none;
        const JsonValue foreign = parse(R"({"data":{"base_url":{"original":"https://evil.example/images/"},"images":{"1":[{"type":"boxart","side":"front","filename":"a.jpg"}]}}})");
        check(!TheGamesDbBoxart::listFrontBoxart(foreign, {"1"}, {}, none) && none.empty(), "a foreign host is never listed");
    }

    std::printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures ? 1 : 0;
}
