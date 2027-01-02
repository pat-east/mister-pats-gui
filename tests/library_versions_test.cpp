// Host-side checks for how GameLibrary::organizeGames groups the versions of a game, here the MSU-1 patches that carry a shorter name than the game.
// Build and run:  make -C tests

#include <cstdio>
#include <string>
#include <vector>

#include <cstdio>
#include <unistd.h>

#include "../src/device/GameLibrary.h"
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
        const std::vector<Game> out = GameLibrary::organizeGames(snes, {game("R-Type III - The Third Lightning (USA)"), game("R-Type III (USA) (MSU1)"), game("Super R-Type (USA)")});
        const Game *rtype = find(out, "R-Type III - The Third Lightning");
        check(out.size() == 2 && rtype && rtype->versions.size() == 2, "R-Type III: the MSU-1 file is a version of the long-named game");
        check(!find(out, "R-Type III"), "...and has no game of its own");
        check(find(out, "Super R-Type") != nullptr, "an unrelated title stays alone");
    }
    {
        const std::vector<Game> out = GameLibrary::organizeGames(snes, {game("Axelay (USA)"), game("Axelay (USA) (MSU1)")});
        check(out.size() == 1 && out[0].versions.size() == 2, "the same title with an MSU-1 tag: as before");
    }
    {   // Not every shorter name is an MSU-1 patch of the longer game.
        const std::vector<Game> out = GameLibrary::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X - Special (USA)")});
        check(out.size() == 2, "without an MSU-1 file two titles stay two games");
        const std::vector<Game> out2 = GameLibrary::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X (USA) (MSU1)"), game("Mega Man X - Special (USA)")});
        check(out2.size() == 2, "a short title that has files of its own is not merged");
        const std::vector<Game> out3 = GameLibrary::organizeGames(snes, {game("Mega Man (USA) (MSU1)"), game("Mega Man - A (USA)"), game("Mega Man - B (USA)")});
        check(out3.size() == 3, "two possible games: nothing is guessed");
    }

    {   // The same name without tags is one game too, and its versions say what they are.
        const auto file = [](const std::string &path, const std::string &name) { Game g; g.name = name; g.path = path; return g; };
        GameSystem psx;
        psx.name = "PlayStation";
        std::vector<Game> out = GameLibrary::organizeGames(psx, {file("/media/usb0/games/PSX/Game", "Game"), file("/media/usb0/games/PSX/Game.chd", "Game")});
        check(out.size() == 1 && out[0].versions.size() == 2 && out[0].versions[0].label == "Folder" && out[0].versions[1].label == "CHD",
              "same name: one game, told apart by the kind of file");
        out = GameLibrary::organizeGames(snes, {file("/media/usb0/games/snes/pal/Axelay (Europe).sfc", "Axelay (Europe)"), file("/media/usb0/games/snes/new/Axelay (Europe).sfc", "Axelay (Europe)")});
        check(out.size() == 1 && out[0].versions[0].label == "Europe, pal" && out[0].versions[1].label == "Europe, new", "...else by the folder");
        out = GameLibrary::organizeGames(snes, {file("/media/fat/games/snes/Axelay.sfc", "Axelay"), file("/media/usb0/games/snes/Axelay.sfc", "Axelay")});
        check(out.size() == 1 && out[0].versions[0].label == "fat" && out[0].versions[1].label == "usb0", "...else by the drive");
    }

    {   // The floppies of a C64 game are the versions of one game, one label each.
        GameSystem c64;
        c64.name = "C64";
        const auto disk = [](const std::string &name) { Game g; g.name = name; g.path = "/media/usb0/games/C64/" + name + ".D64"; return g; };
        const std::vector<Game> out = GameLibrary::organizeGames(c64, {disk("221B Baker Street (USA) (Disk 1)"), disk("221B Baker Street (USA) (Disk 2) (Case Disk 1)"),
                                                                   disk("Alice in Videoland (Europe) (Side A)"), disk("Alice in Videoland (Europe) (Side B)"),
                                                                   disk("Pitstop II (USA)")});
        const Game *baker = find(out, "221B Baker Street");
        check(out.size() == 3 && baker && baker->versions.size() == 2, "C64: the disks of one title are one game");
        check(baker && baker->versions[0].label == "USA, Disk 1" && baker->versions[1].label == "USA, Disk 2, Case Disk 1", "...labelled with the disk");
        const Game *alice = find(out, "Alice in Videoland");
        check(alice && alice->versions.size() == 2 && alice->versions[1].label == "Europe, Side B", "...and the sides");
        check(find(out, "Pitstop II (USA)") || find(out, "Pitstop II"), "a single disk stays a game of its own");
    }

    {   // TOSEC names: year and publisher are left out, the dump tags too, and a save disk is a version of its own.
        GameSystem c64;
        c64.name = "C64";
        const auto disk = [](const std::string &name) { Game g; g.name = name; g.path = "/media/usb0/games/C64/" + name + ".d64"; return g; };
        const std::vector<Game> out = GameLibrary::organizeGames(c64, {
            disk("Alter Ego Female (1985)(Activision)(Disk 1 of 3 Side A)[Up]"), disk("Alter Ego Female (1985)(Activision)(Disk 1 of 3 Side B)[Down]"),
            disk("Alter Ego Female (1985)(Activision)(Disk 2 of 3 Side A)[Up]"),
            disk("Maniac Mansion (1987)(Lucasfilm Games)(de)(Side A)[cr BB]"), disk("Maniac Mansion (1987)(Lucasfilm Games)(de)(Side B)[cr BB]"),
            disk("Ultima II - The Revenge of the Enchantress! (1984)(Sierra Online)(Side A)(Boot Disk)[cr Rik]"),
            disk("Ultima II - The Revenge of the Enchantress! (1984)(Sierra Online)(Side B)(Player Disk)[cr Rik]"),
            disk("Bard's Tale II, The - The Destiny Knight (1988)(Electronic Arts)"),
            disk("Bard's Tale II, The - The Destiny Knight (1988)(Electronic Arts)[save disk - Character Disk]"),
            disk("Bard's Tale III, The - Thief of Fate (1991)(Electronic Arts)(Disk 1 of 2)(Thief)[cr RZR]"),
            disk("Bard's Tale III, The - Thief of Fate (1991)(Electronic Arts)(Disk 2 of 2)(Data)")});
        check(out.size() == 5, "TOSEC: five games from eleven files");
        const Game *alter = find(out, "Alter Ego Female");
        check(alter && alter->versions.size() == 3 && alter->versions[0].label == "Disk 1 of 3 Side A", "TOSEC: year, publisher and [Up] are not in the label");
        const Game *maniac = find(out, "Maniac Mansion");
        check(maniac && maniac->versions.size() == 2 && maniac->versions[1].label == "de, Side B", "TOSEC: [cr BB] is dropped, the language stays");
        const Game *ultima = find(out, "Ultima II - The Revenge of the Enchantress!");
        check(ultima && ultima->versions.size() == 2 && ultima->versions[0].label == "Side A, Boot Disk", "TOSEC: a boot disk is labelled so");
        const Game *bard2 = find(out, "Bard's Tale II, The - The Destiny Knight");
        check(bard2 && bard2->versions.size() == 2 && bard2->versions[0].label == "Standard" && bard2->versions[1].label == "Save disk", "TOSEC: a save disk is a version");
        const Game *bard3 = find(out, "Bard's Tale III, The - Thief of Fate");
        check(bard3 && bard3->versions.size() == 2 && bard3->versions[0].label == "Disk 1 of 2, Thief", "TOSEC: more labels stay");
    }

    {   // A folder holding the disks of one game is that game, named like the folder; a folder that only sorts is not.
        GameSystem c64;
        c64.name = "C64";
        c64.romDirs = {"/media/usb0/games/C64"};
        const auto in = [](const std::string &folder, const std::string &file) {
            Game g; g.name = file; g.path = "/media/usb0/games/C64/" + folder + (folder.empty() ? "" : "/") + file + ".d64"; return g; };
        const std::vector<Game> out = GameLibrary::organizeGames(c64, {
            in("Maniac Mansion", "Maniac Mansion (1987)(Lucasfilm Games)(de)(Side A)[cr BB]"), in("Maniac Mansion", "Maniac Mansion (1987)(Lucasfilm Games)(de)(Side B)[cr BB]"),
            in("Sorted A", "Aztec Challenge (USA)"), in("Sorted A", "Archon (USA)"),
            in("", "Pitstop II (USA)")});
        const Game *maniac = find(out, "Maniac Mansion");
        check(maniac && maniac->versions.size() == 2 && maniac->path.find("Side A") != std::string::npos, "a folder of disks is one game named like the folder");
        check(find(out, "Aztec Challenge (USA)") || find(out, "Aztec Challenge"), "a folder of different titles only sorts: the files stay games");
        check(out.size() == 4, "...four games in all");
    }

    {   // A disc game filed as Game/PAL/ and Game/NTSC/ is one game with the regions as versions.
        GameSystem psx;
        psx.name = "PlayStation";
        psx.discBased = true;
        psx.romDirs = {"/media/usb0/games/PSX"};
        const std::string base = "/media/usb0/games/PSX/";
        check(GameLibrary::nameFor(psx, base + "Crash/PAL") == "Crash (PAL)", "Game/PAL is named after the game");
        check(GameLibrary::nameFor(psx, base + "PAL") == "PAL", "a region folder in the system folder keeps its name");
        check(GameLibrary::nameFor(psx, base + "NTSC/PAL") == "PAL", "a region inside a region folder is not renamed");
        check(GameLibrary::nameFor(snes, "/media/usb0/games/SNES/Zelda/PAL") == "PAL", "only disc systems are renamed");
        std::vector<Game> in;
        for (const char *region : {"PAL", "NTSC", "NTSC-J"}) {
            Game g;
            g.path = base + "Crash/" + region;
            g.name = GameLibrary::nameFor(psx, g.path);
            in.push_back(g);
        }
        Game other;
        other.path = base + "Spyro/PAL";
        other.name = GameLibrary::nameFor(psx, other.path);
        in.push_back(other);
        const std::vector<Game> out = GameLibrary::organizeGames(psx, in);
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
            g.name = GameLibrary::nameFor(psx, g.path);
            in.push_back(g);
        }
        const std::vector<Game> out = GameLibrary::organizeGames(psx, in);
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
        check(b.lookup("PlayStation", "Doom", {"/usb0/games/PSX/Doom/Doom.cue"}).empty() && b.lookup("Saturn", "Disruptor", both).empty(),
              "it belongs to this game's files on this system only");
        check(b.lookup("PlayStation", "Disruptor (shown under another name)", both) == both[1], "the file decides, not the title");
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
