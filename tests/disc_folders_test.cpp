// Host-side checks for which folders of a disc system are games (src/device/DiscFolders.h).
//
// The case that started it: PSX/NTSC/ and PSX/PAL/ hold a folder per game. They must not turn
// into one game each. A multi-disc game kept in one folder must stay one game.
//
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/device/DiscFolders.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-66s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string root;

void make(const std::string &relative) {
    // a path ending in "/" is a folder, anything else a file
    std::string path = root + "/" + relative;
    for (size_t i = root.size() + 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
    if (relative.back() != '/') std::ofstream(path).put('x');
}

discfolders::Rules rules() {
    discfolders::Rules r;
    r.isImage = [](const std::string &f) {
        const size_t dot = f.find_last_of('.');
        if (dot == std::string::npos) return false;
        const std::string e = discfolders::lower(f.substr(dot + 1));
        return e == "cue" || e == "chd" || e == "iso";
    };
    r.isIgnoredDir = [](const std::string &f) { return f == "images" || f == "media"; };
    return r;
}

// the games below `folder` as paths relative to the root, sorted
std::set<std::string> games(const std::string &folder) {
    std::set<std::string> out;
    for (const std::string &g : discfolders::gamesIn(root + "/" + folder, rules()))
        out.insert(g.substr(root.size() + 1));
    return out;
}

using Set = std::set<std::string>;

} // namespace

int main() {
    char templ[] = "/tmp/disc_folders_XXXXXX";
    if (!mkdtemp(templ)) return 1;
    root = templ;

    // The reported case: a folder per game inside NTSC and PAL
    make("A/NTSC/Crash/Crash.cue");
    make("A/NTSC/Spyro/Spyro.cue");
    make("A/PAL/Crash/Crash.cue");
    check(games("A/NTSC") == Set({"A/NTSC/Crash", "A/NTSC/Spyro"}), "NTSC holds two games: two entries");
    check(games("A/PAL") == Set({"A/PAL/Crash"}), "PAL holds one game: that game, not PAL");

    // Loose images of several titles in a sorting folder
    make("B/NTSC/Crash.chd");
    make("B/NTSC/Spyro.chd");
    check(games("B/NTSC") == Set({"B/NTSC/Crash.chd", "B/NTSC/Spyro.chd"}), "loose images of two titles: one entry each");

    // A game folder stays a game
    make("C/Crash/Crash.cue");
    make("C/Crash/Crash (Track 1).bin");
    check(games("C/Crash") == Set({"C/Crash"}), "a folder with one cue is the game");

    // Multi-disc games
    make("D/FF7/FF7 (Disc 1).cue");
    make("D/FF7/FF7 (Disc 2).cue");
    make("D/FF7/FF7 (Disc 3).cue");
    check(games("D/FF7") == Set({"D/FF7"}), "discs of one title in one folder: one game");
    make("E/FF8/Disc 1/disc1.cue");
    make("E/FF8/Disc 2/disc2.cue");
    check(games("E/FF8") == Set({"E/FF8"}), "Disc 1 and Disc 2 folders: one game");
    make("F/FF9/CD1/a.cue");
    make("F/FF9/CD2/b.cue");
    check(games("F/FF9") == Set({"F/FF9"}), "CD1 and CD2 folders: one game");
    make("G/NTSC/FF7/Disc 1/a.cue");
    make("G/NTSC/FF7/Disc 2/b.cue");
    make("G/NTSC/Crash/Crash.cue");
    check(games("G/NTSC") == Set({"G/NTSC/FF7", "G/NTSC/Crash"}), "sorting folder with a multi-disc game and a single one");
    make("H/Disc 1.cue");
    make("H/Disc 2.cue");
    check(games("H") == Set({"H"}), "files named Disc 1 and Disc 2: one game");

    // A download unpacked into a folder of the same name
    make("I/Game/Game/Game.cue");
    check(games("I/Game") == Set({"I/Game/Game"}), "Game/Game/Game.cue: the inner folder");

    // BIOS folders are no games
    make("J/Europe/cd_bios.rom");
    check(games("J/Europe").empty(), "a folder with only a BIOS is nothing");

    // Two levels of sorting
    make("K/NTSC/RPG/FF/FF.cue");
    make("K/NTSC/RPG/Dragon/Dragon.cue");
    check(games("K/NTSC") == Set({"K/NTSC/RPG/FF", "K/NTSC/RPG/Dragon"}), "sorting folders inside sorting folders");

    // Depth limit
    make("L/a/b/c/Deep/Deep.cue");
    check(games("L").empty(), "folders deeper than three levels are not followed");

    // Ignored folders
    make("M/NTSC/images/pic.cue");
    make("M/NTSC/Crash/Crash.cue");
    check(games("M/NTSC") == Set({"M/NTSC/Crash"}), "an ignored folder is skipped");

    // The disc markers
    using discfolders::discTitle;
    check(discTitle("Game (Disc 2).cue", true) == "game", "(Disc 2) is cut off");
    check(discTitle("Game [Disc 1 of 3].chd", true) == "game", "[Disc 1 of 3] is cut off");
    check(discTitle("Game - CD2.cue", true) == "game", "- CD2 is cut off");
    check(discTitle("Game Disk 3", false) == "game", "Disk 3 is cut off");
    check(discTitle("Disc 1", false).empty(), "a bare Disc 1 leaves no title");
    check(discTitle("Abcd 2", false) == "abcd 2", "a title ending in cd and a number is no disc");
    check(discTitle("Final Fantasy VII", false) == "final fantasy vii", "no number: unchanged");
    check(discfolders::looksLikeDisc("Disc 2") && !discfolders::looksLikeDisc("NTSC"), "Disc 2 looks like a disc, NTSC does not");

    std::string cleanup = "rm -rf " + root;
    if (std::system(cleanup.c_str()) != 0) std::printf("(could not remove %s)\n", root.c_str());
    std::printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
