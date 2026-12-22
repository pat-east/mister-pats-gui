// Host-side checks for how Library::organizeGames groups the versions of a game, here the MSU-1 patches that carry a shorter name than the game.
// Build and run:  make -C tests

#include <cstdio>
#include <string>
#include <vector>

#include <cstdio>
#include <unistd.h>

#include "../src/device/Library.h"
#include "../src/device/VersionChoice.h"

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}
Game game(const std::string &name) {
    Game g;
    g.name = name;
    g.path = "/media/usb0/games/snes/" + name + ".zip";
    return g;
}
const Game *find(const std::vector<Game> &games, const std::string &name) {
    for (const Game &g : games) if (g.name == name) return &g;
    return nullptr;
}
}  // namespace

int main() {
    GameSystem snes;
    snes.name = "SNES";

    {
        const std::vector<Game> out = Library::organizeGames(snes, {game("R-Type III - The Third Lightning (USA)"), game("R-Type III (USA) (MSU1)"), game("Super R-Type (USA)")});
        const Game *rtype = find(out, "R-Type III - The Third Lightning");
        check(out.size() == 2 && rtype && rtype->versions.size() == 2, "R-Type III: the MSU-1 file is a version of the long-named game");
        check(!find(out, "R-Type III"), "...and has no game of its own");
        check(find(out, "Super R-Type") != nullptr, "an unrelated title stays alone");
    }
    {
        const std::vector<Game> out = Library::organizeGames(snes, {game("Axelay (USA)"), game("Axelay (USA) (MSU1)")});
        check(out.size() == 1 && out[0].versions.size() == 2, "the same title with an MSU-1 tag: as before");
    }
    {   // Not every shorter name is an MSU-1 patch of the longer game.
        const std::vector<Game> out = Library::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X - Special (USA)")});
        check(out.size() == 2, "without an MSU-1 file two titles stay two games");
        const std::vector<Game> out2 = Library::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X (USA) (MSU1)"), game("Mega Man X - Special (USA)")});
        check(out2.size() == 2, "a short title that has files of its own is not merged");
        const std::vector<Game> out3 = Library::organizeGames(snes, {game("Mega Man (USA) (MSU1)"), game("Mega Man - A (USA)"), game("Mega Man - B (USA)")});
        check(out3.size() == 3, "two possible games: nothing is guessed");
    }

    {   // A disc game filed as Game/PAL/ and Game/NTSC/ is one game with the regions as versions.
        GameSystem psx;
        psx.name = "PlayStation";
        psx.discBased = true;
        psx.romDirs = {"/media/usb0/games/PSX"};
        const std::string base = "/media/usb0/games/PSX/";
        check(Library::nameFor(psx, base + "Crash/PAL") == "Crash (PAL)", "Game/PAL is named after the game");
        check(Library::nameFor(psx, base + "PAL") == "PAL", "a region folder in the system folder keeps its name");
        check(Library::nameFor(psx, base + "NTSC/PAL") == "PAL", "a region inside a region folder is not renamed");
        check(Library::nameFor(snes, "/media/usb0/games/SNES/Zelda/PAL") == "PAL", "only disc systems are renamed");
        std::vector<Game> in;
        for (const char *region : {"PAL", "NTSC", "NTSC-J"}) {
            Game g;
            g.path = base + "Crash/" + region;
            g.name = Library::nameFor(psx, g.path);
            in.push_back(g);
        }
        Game other;
        other.path = base + "Spyro/PAL";
        other.name = Library::nameFor(psx, other.path);
        in.push_back(other);
        const std::vector<Game> out = Library::organizeGames(psx, in);
        const Game *crash = find(out, "Crash");
        check(crash && crash->versions.size() == 3, "three regions of one game: one entry with three versions");
        check(crash && crash->versions.size() == 3 && crash->versions[1].label == "NTSC", "the version is labelled with the region");
        const Game *spyro = find(out, "Spyro");
        check(spyro && spyro->versions.empty(), "a game with one region: one entry, no choice");
    }

    {   // The discs of one game as folders side by side: one game, each disc a choice (the detail view lists them as discs).
        GameSystem psx;
        psx.name = "PlayStation";
        psx.discBased = true;
        psx.romDirs = {"/media/usb0/games/PSX"};
        std::vector<Game> in;
        for (const char *folder : {"Final Fantasy VII (CD 1)", "Final Fantasy VII (CD 2)", "Final Fantasy VII (Disc 3)", "Crash Bandicoot"}) {
            Game g;
            g.path = std::string("/media/usb0/games/PSX/") + folder;
            g.name = Library::nameFor(psx, g.path);
            in.push_back(g);
        }
        const std::vector<Game> out = Library::organizeGames(psx, in);
        const Game *ff = find(out, "Final Fantasy VII");
        check(out.size() == 2 && ff && ff->versions.size() == 3, "(CD 1), (CD 2), (Disc 3) folders: one game with three discs");
        check(ff && ff->versions[0].label == "CD 1", "each disc is labelled with its marker");
    }

    {   // The version the user chose last is what a plain start takes next time (VersionChoice).
        const std::string file = "/tmp/version-choice-test-" + std::to_string(getpid()) + ".txt";
        std::remove(file.c_str());
        const std::vector<std::string> both = {"/usb0/games/PSX/Disruptor/Disruptor.cue", "/usb0/games/PSX/Disruptor (USA)/Disruptor.cue"};
        VersionChoice a;
        a.load(file);
        check(a.lookup("PlayStation", "Disruptor", both).empty(), "no choice made yet: nothing remembered");
        check(a.remember("PlayStation", "Disruptor", both[1]), "a chosen version is written");
        VersionChoice b;   // another start of the program reads it again
        b.load(file);
        check(b.lookup("PlayStation", "Disruptor", both) == both[1], "the choice survives a restart");
        check(b.lookup("PlayStation", "Doom", both).empty() && b.lookup("Saturn", "Disruptor", both).empty(), "it belongs to this game on this system only");
        b.remember("PlayStation", "Disruptor", both[0]);
        VersionChoice c;
        c.load(file);
        check(c.lookup("PlayStation", "Disruptor", both) == both[0], "a later choice replaces the earlier one");
        check(c.lookup("PlayStation", "Disruptor", {both[1]}).empty(), "a file that is gone or renamed no longer matches");
        check(!c.remember("PlayStation", "Bad\ttitle", both[0]) && !c.remember("", "T", both[0]), "a field with a tab or nothing in it is refused");
        std::remove(file.c_str());
    }

    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
