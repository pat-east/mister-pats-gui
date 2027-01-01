// Host-side checks for LibretroIndex's arcade lookup: a cover is chosen by the whole title,
// brackets included, because in MAME's set every ROM revision has its own — see docs/ARCADE.md,
// "Scraper and box art", for the real wrong-cover bug the loose match alone would have shipped.
//
// Build and run:  make -C tests

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "../src/device/LibretroIndex.h"
#include "../src/device/RegionOrder.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-58s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

} // namespace

int main() {
    // "Pictures follow": the region a picture is asked in (ScreenScraper).
    regions::setOrder("eu,us,jp");
    const std::string usaFile = "/media/fat/games/Saturn/Alpha (USA)/Alpha (USA).cue";
    bool regionsRight = regions::pictureRegion(usaFile) == "eu";   // the order wins
    regions::state().artFromFile = true;
    regionsRight = regionsRight && regions::pictureRegion(usaFile) == "us" && regions::pictureRegion("/g/Alpha.cue") == "eu" &&
                   regions::pictureRegion("/g/Alpha (USA, Europe).sfc") == "eu" && regions::pictureRegion("/g (Japan)/Alpha.sfc") == "eu";
    regions::state().artFromFile = false;
    if (!regionsRight) { std::printf("the region of a picture    FAILED\n"); return 1; }
    regions::setOrder("us,eu,jp");   // the matching below is told with USA first
    // The server's real listing for these, percent-encoded, in its real (alphabetical) order.
    const std::string listing = "/tmp/mister-gui-libretro-test.html";
    {
        std::ofstream out(listing);
        out << "<a href=\"Killer%20Instinct%20(proto%20v4.7).png\">x</a>\n"
               "<a href=\"Killer%20Instinct%20(v1.0).png\">x</a>\n"
               "<a href=\"Killer%20Instinct%20(v1.5d).png\">x</a>\n"
               "<a href=\"Killer%20Instinct.png\">x</a>\n"
               "<a href=\"3%20Count%20Bout%20_%20Fire%20Suplex.png\">x</a>\n"
               "<a href=\"10%20Yard%20Fight%20(Vs.%20version%20World,%2011_05_84).png\">x</a>\n"
               "<a href=\"Parodius%20(Europe).png\">x</a>\n"
               "<a href=\"Teenage%20Mutant%20Ninja%20Turtles%20IV%20-%20Turtles%20in%20Time%20(USA).png\">x</a>\n"
               "<a href=\"Teenage%20Mutant%20Ninja%20Turtles%20IV%20-%20Turtles%20in%20Time%20(Australia).png\">x</a>\n"
               "<a href=\"Legend%20of%20Zelda%2C%20The%20-%20A%20Link%20to%20the%20Past%20(USA).png\">x</a>\n"
               "<a href=\"Legend%20of%20Zelda%2C%20The%20-%20A%20Link%20to%20the%20Past%20-%20Redux%20(USA).png\">x</a>\n"
               "<a href=\"Super%20Star%20Wars%20(USA).png\">x</a>\n"
               "<a href=\"Super%20Mario%20World%202%20-%20Yoshi%27s%20Island%20(USA).png\">x</a>\n"
               "<a href=\"Ghosts%27n%20Goblins%20(World%2C%20rev%20A).png\">x</a>\n"
               "<a href=\"Contra%20III%20-%20The%20Alien%20Wars%20(USA)%20(Beta).png\">x</a>\n"
               "<a href=\"Contra%20III%20-%20The%20Alien%20Wars%20(USA)%20(Virtual%20Console).png\">x</a>\n"
               "<a href=\"Contra%20III%20-%20The%20Alien%20Wars%20(USA).png\">x</a>\n"
               "<a href=\"Contra%20III%20-%20The%20Alien%20Wars%20(World)%20(Contra%20Anniversary%20Collection).png\">x</a>\n"
               "<a href=\"Sid%20Meier%27s%20Civilization%20(USA)%20(Beta).png\">x</a>\n"
               "<a href=\"Sid%20Meier%27s%20Civilization%20(USA).png\">x</a>\n"
               "<a href=\"Civilization%20-%20Sekai%20Shichi%20Daibunmei%20(Japan).png\">x</a>\n"
               "<a href=\"Todd%20McFarlane%27s%20Spawn%20-%20The%20Video%20Game%20(Europe).png\">x</a>\n"
               "<a href=\"Todd%20McFarlane%27s%20Spawn%20-%20The%20Video%20Game%20(USA).png\">x</a>\n"
               "<a href=\"Yoshi%27s%20Island%20Preview%20(USA).png\">x</a>\n"
               "<a href=\"Magical%20Quest%203%20Starring%20Mickey%20and%20Donald%20(Europe).png\">x</a>\n"
               "<a href=\"P.O.W.%20-%20Prisoners%20of%20War%20(USA).png\">x</a>\n"
               "<a href=\"David%20Crane%27s%20The%20Rescue%20of%20Princess%20Blobette%20(Europe).png\">x</a>\n"
               "<a href=\"James%20Pond%202%20-%20Codename%20RoboCod%20(Europe).png\">x</a>\n"
               "<a href=\"Datach%20-%20Yu%20Yu%20Hakusho%20-%20Bakutou%20Ankoku%20Bujutsukai%20(Japan).png\">x</a>\n"
               "<a href=\"World%20of%20Illusion%20Starring%20Mickey%20Mouse%20and%20Donald%20Duck%20(Europe).png\">x</a>\n"
               "<a href=\"Garry%20Kitchen%27s%20Super%20Battletank%20-%20War%20in%20the%20Gulf%20(USA).png\">x</a>\n"
               "<a href=\"Bubsy%20in%20Fractured%20Furry%20Tales%20(World).png\">x</a>\n"
               "<a href=\"Rockman%202_%20The%20Power%20Fighters%20(Japan%20960708).png\">x</a>\n"
               "<a href=\"Duel%20Masters%20(Japan).png\">x</a>\n"
               "<a href=\"King%20of%20Fighters%20%2799%2C%20The%20(Japan).png\">x</a>\n"
               "<a href=\"Ridge%20Racer%20Bonus%20Turbo%20Mode%20Disc%20(Europe).png\">x</a>\n"
               "<a href=\"Ridge%20Racer%20Bonus%20Turbo%20Mode%20Disc%20(Japan).png\">x</a>\n";
    }

    LibretroIndex index;
    check(index.parse(listing), "a listing parses");
    {   // every entry of the same title, for the box art picker
        const std::vector<std::string> all = index.matchAll("Contra III - The Alien Wars (USA)");
        check(all.size() >= 3 && all[0] == "Contra III - The Alien Wars (USA)", "matchAll: the exact title first");
        bool beta = false, vc = false, world = false;
        for (const std::string &n : all) { beta = beta || n.find("(Beta)") != std::string::npos; vc = vc || n.find("Virtual Console") != std::string::npos; world = world || n.find("(World)") != std::string::npos; }
        check(beta && vc && world, "matchAll: the other revisions and regions of the same title follow");
        check(index.matchAll("Contra III - The Alien Wars (USA)", 2).size() == 2, "matchAll: at most `limit`");
        check(index.matchAll("A Game Libretro Never Heard Of").empty(), "matchAll: nothing for an unknown title");
        std::vector<std::string> unique = all;
        std::sort(unique.begin(), unique.end());
        check(std::adjacent_find(unique.begin(), unique.end()) == unique.end(), "matchAll: no name twice");
    }

    // The bug: the loose match drops every bracket, so all four are one title and the first
    // one listed — a prototype — wins.
    check(index.match("Killer Instinct (v1.5d)") == "Killer Instinct (proto v4.7)",
          "the loose match really does pick the wrong revision");

    check(index.match("Parodius - Non-Sense Fantasy") == "Parodius (Europe)",
          "Parodius - Non-Sense Fantasy finds libretro's Parodius (Europe)");

    check(index.match("Teenage Mutant Ninja Turtles 4 (US) (MSU-1)") == "Teenage Mutant Ninja Turtles IV - Turtles in Time (USA)",
          "a numeral and a missing subtitle: 4 finds IV - Turtles in Time");
    check(index.match("The Legend of Zelda a Link to the Past (US) (MSU-1)") == "Legend of Zelda, The - A Link to the Past (USA)",
          "a leading The and no dash find the catalog's ', The - ' form");
    check(index.match("Super Star Wars A New Hope (US) (MSU-1)") == "Super Star Wars (USA)", "Super Star Wars A New Hope");
    check(index.match("Yoshi Island (US) (MSU-1)") == "Super Mario World 2 - Yoshi's Island (USA)", "Yoshi Island");

    check(LibretroIndex::fallbackPlatformFor("snes") == LibretroIndex::platformFor("NES"), "SNES falls back to the NES covers");
    check(LibretroIndex::fallbackPlatformFor("MegaDrive") == LibretroIndex::platformFor("SMS"), "Mega Drive falls back to Master System");
    check(LibretroIndex::fallbackPlatformFor("NES").empty(), "a system with no sibling has no fallback");

    check(index.match("Contra III - The Alien Wars (USA) (MSU1)") == "Contra III - The Alien Wars (USA)",
          "a store edition (Virtual Console, a collection) does not beat the plain cover");
    check(index.preferred("Super Star Wars (USA)") == "Super Star Wars (USA)", "with USA first the USA cover stays");
    check(index.match("Civilization (USA)") == "Sid Meier's Civilization (USA)", "a title without the licence holder's name finds it");
    check(index.match("Spawn (USA)") == "Todd McFarlane's Spawn - The Video Game (USA)", "the licence holder and the subtitle can both be missing");
    check(index.match("Civilization (Japan)") == "Civilization - Sekai Shichi Daibunmei (Japan)",
          "the Japanese ROM gets the Japanese cover, not the USA one");
    check(index.match("Disney's Magical Quest 3 Starring Mickey & Donald (E)(Rising Sun)") == "Magical Quest 3 Starring Mickey and Donald (Europe)",
          "a Disney's prefix and an ampersand do not hide a title");
    check(index.match("Prisoners of War (USA)") == "P.O.W. - Prisoners of War (USA)", "a short label before the title can be missing");
    check(index.match("Rescue of Princess Blobette, The") == "David Crane's The Rescue of Princess Blobette (Europe)", "an article at the end, a name at the front");
    check(index.match("James Pond II - Codename RoboCod") == "James Pond 2 - Codename RoboCod (Europe)", "a roman numeral is the digit");
    check(index.match("Yu Yu Hakusho - Bakutou Ankoku Bujutsukai (J) (Datach) [!]") == "Datach - Yu Yu Hakusho - Bakutou Ankoku Bujutsukai (Japan)",
          "a Datach cartridge's title carries the label");
    check(index.match("World of Illusion starring Mickey Mouse & Donald Duck (USA, Europe)") ==
              "World of Illusion Starring Mickey Mouse and Donald Duck (Europe)", "and against an ampersand, regions in a list");
    check(index.match("Super Battletank - War in the Gulf (USA)") == "Garry Kitchen's Super Battletank - War in the Gulf (USA)", "a name at the front, subtitle kept");
    check(index.match("King of Fighters- The '99 (USA)") == "King of Fighters '99, The (Japan)", "a cover of another region beats none");
    check(index.match("Ridge Racer Bonus Turbo Mode Disc (USA)") == "Ridge Racer Bonus Turbo Mode Disc (Europe)", "of several regions the better one is taken");
    check(index.match("Duel Masters 2 (J)").empty(), "a sequel never takes the first game's cover");
    check(index.match("Island (USA)").empty(), "a one-word owner is no licence holder (Yoshi's Island)");
    check(index.matchExact("Killer Instinct (v1.5d)") == "Killer Instinct (v1.5d)",
          "the exact match picks the revision asked for");
    check(index.matchExact("Killer Instinct (v1.0)") == "Killer Instinct (v1.0)",
          "and another one");
    check(index.matchExact("Killer Instinct") == "Killer Instinct",
          "a title with no revision finds the plain one");
    check(index.matchExact("killer  instinct (V1.5D) ") == "Killer Instinct (v1.5d)",
          "case and stray spaces do not matter");
    check(index.matchExact("Killer Instinct (v9.9)").empty(),
          "a revision the server lacks finds nothing, to fall back on the loose match");

    check(index.matchExact("3 Count Bout : Fire Suplex") == "3 Count Bout _ Fire Suplex",
          "a character the server replaced still lines up");
    check(index.matchExact("Ghosts'n Goblins (World, rev A)") == "Ghosts'n Goblins (World, rev A)",
          "an apostrophe and comma survive percent-decoding");
    check(index.matchExact("10 Yard Fight (Vs. version World, 11/05/84)") ==
              "10 Yard Fight (Vs. version World, 11_05_84)",
          "slashes in a date line up with the server's underscores");

    check(LibretroIndex::platformFor("Arcade") == "MAME", "Arcade maps to the MAME platform");

    check(index.match("Bubsy - Fractured Furry Tails (1994)") == "Bubsy in Fractured Furry Tales (World)", "\"in\" and one wrong letter: Bubsy");
    check(index.match("Bubsy - Fractured Furry Tales (1994)") == "Bubsy in Fractured Furry Tales (World)", "\"in\" alone is no word");
    check(index.match("Mega Man 2 The Power Fighters (USA 960708)") == "Rockman 2_ The Power Fighters (Japan 960708)", "Mega Man is Rockman");
    // One index object serves every system in turn (the scraper reuses it): the loose keys of the first system must not outlive its listing.
    {
        const std::string second = "/tmp/mister-gui-libretro-test2.html";
        { std::ofstream out(second); out << "<a href=\"Sid%20Meier%27s%20Pirates%21%20(USA).png\">x</a>\n"; }
        LibretroIndex reused;
        reused.parse(listing);
        check(!reused.match("Civilization (USA)").empty(), "loose match on the first listing");
        reused.parse(second);
        check(reused.match("Civilization (USA)").empty(), "...none left over after another listing is read");
        check(!reused.match("Pirates! (USA)").empty(), "...and the new listing is matched loosely");
        std::remove(second.c_str());
    }

    std::remove(listing.c_str());
    // --- a symlinked alias on libretro's GitHub mirror ----------------------------------------------------------
    // "Axelay (USA) (Sample).png" is a symlink to "Axelay (USA).png"; the raw server sends its target's name (16 bytes), not a picture.
    check(LibretroIndex::aliasTarget("Axelay (USA).png") == "Axelay (USA).png", "an alias file holds the target's name");
    check(LibretroIndex::aliasTarget("Axelay (USA).png\n") == "Axelay (USA).png", "...a trailing line break is fine");
    check(LibretroIndex::aliasTarget("../Named_Snaps/x.png").empty(), "a path is not followed (only a plain file name)");
    check(LibretroIndex::aliasTarget("a/b.png").empty() && LibretroIndex::aliasTarget("..png").empty(), "...nor a folder or a dot dot");
    check(LibretroIndex::aliasTarget("Name.jpg").empty() && LibretroIndex::aliasTarget("").empty(), "other text is no alias");
    check(LibretroIndex::aliasTarget(std::string("\x89PNG\r\n\x1a\n....png")).empty(), "a real picture is no alias");
    check(LibretroIndex::aliasTarget(std::string(300, 'a') + ".png").empty(), "a long text is no alias");
    check(LibretroIndex::aliasUrl("https://raw.githubusercontent.com/libretro-thumbnails/N/master/Named_Boxarts/Axelay%20%28USA%29%20%28Sample%29.png", "Axelay (USA).png") ==
              "https://raw.githubusercontent.com/libretro-thumbnails/N/master/Named_Boxarts/Axelay%20%28USA%29.png",
          "the alias's target is asked for in the same folder");

    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
