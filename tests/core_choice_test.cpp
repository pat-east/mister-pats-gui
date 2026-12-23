// Host-side checks for the core builds the core index lists and for the user's choice of a core per system (issue #7).
//
// Build and run:  make -C tests

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "CoreAssociations.h"
#include "CoreIndex.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

void touch(const std::string &path) {
    for (size_t slash = path.find('/', 1); slash != std::string::npos; slash = path.find('/', slash + 1))
        mkdir(path.substr(0, slash).c_str(), 0755);
    std::ofstream(path) << "x";
}

const CoreIndex::Build *byLabel(const std::vector<CoreIndex::Build> &builds, const std::string &label) {
    for (const CoreIndex::Build &b : builds)
        if (b.label == label) return &b;
    return nullptr;
}

} // namespace

int main() {
    char tmpl[] = "/tmp/core-choice-XXXXXX";
    const std::string base = mkdtemp(tmpl);

    // ---- A card with originals and DB9 builds side by side, several dates of one core, and variants of one name.
    const std::string card = base + "/card";
    touch(card + "/_Console/GBA_20261001_aaaaaaa.rbf");
    touch(card + "/_Console/GBA_20261024_512d970_DB9.rbf");
    touch(card + "/_Console/GBA2P_20261024_5237288_DB9.rbf");
    touch(card + "/_Console/TurboGrafx16_20261024_963be1d_DB9.rbf");
    touch(card + "/_Computer/Apple-II_20260603.rbf");
    touch(card + "/_Computer/Apple-II_20261013.rbf");
    touch(card + "/_Computer/Apple-III_20261024.rbf");
    touch(card + "/_Computer/Minimig_20261024_bbbbbbb_DB9.rbf");
    touch(card + "/_Computer/MinimigUSERIO2_20261024_aaaaaaa_DB9.rbf");
    touch(card + "/_Computer/Atari 2600.mgl");

    touch(card + "/mister-pat/retroachievements/cores/NES.rbf");
    touch(card + "/mister-pat/retroachievements/cores/SNES.rbf");

    CoreIndex cores;
    cores.scan({card});
    const std::vector<CoreIndex::Build> builds = cores.builds();

    check(byLabel(builds, "GBA") && byLabel(builds, "GBA (DB9)"), "a DB9 build is a core of its own beside the plain one");
    check(byLabel(builds, "GBA2P (DB9)") && !byLabel(builds, "GBA2P"), "a name that only has a DB9 build is listed with it");
    check(builds.size() == 11, "one entry per name and variant, not per file");

    const CoreIndex::Build *apple = byLabel(builds, "Apple-II");
    check(apple && apple->date == "20261013", "dated builds of one core are one entry, with the newest date");
    check(apple && apple->path == "_Computer/Apple-II", "a core without variants is named without its date, Main takes the newest");
    check(apple && apple->group == "Computers" && apple->id == "_Computer/Apple-II", "its group and id");

    const CoreIndex::Build *plain = byLabel(builds, "GBA");
    const CoreIndex::Build *db9 = byLabel(builds, "GBA (DB9)");
    check(plain && plain->path == "_Console/GBA_20261001_aaaaaaa", "with two variants of one name the file is named, not left to Main");
    check(db9 && db9->path == "_Console/GBA_20261024_512d970_DB9", "and the DB9 build names its own file");
    check(plain && db9 && plain->date == "20261001" && db9->date == "20261024", "each variant has its own date");

    const CoreIndex::Build *tg = byLabel(builds, "TurboGrafx16 (DB9)");
    check(tg && tg->path == "_Console/TurboGrafx16", "a single DB9 build needs no file name");

    check(cores.find({"GBA"}) == "_Console/GBA_20261001_aaaaaaa", "the automatic core is the plain one where both exist");
    check(cores.find({"TurboGrafx-16 CD", "TGFX16-CD"}) == "_Console/TurboGrafx16", "a CD folder finds the DB9 core of the cartridge system");
    check(cores.find({"Amiga", "Minimig"}) == "_Computer/Minimig", "Minimig, not its USERIO2 variant");
    check(byLabel(builds, "MinimigUSERIO2 (DB9)") != nullptr, "the USERIO2 core can still be chosen by hand");
    check(byLabel(builds, "Atari 2600") && byLabel(builds, "Atari 2600")->date.empty(), "an mgl without a date is a core, too");

    // ---- RetroAchievements cores: builds of their own, for the user to choose, never found by name.
    const CoreIndex::Build *ra = byLabel(builds, "NES (RetroAchievements)");
    check(ra && ra->group == "RetroAchievements" && ra->path == "mister-pat/retroachievements/cores/NES", "ra: a RetroAchievements core is a build of its own, in its own group");
    check(ra && ra->date.size() == 8, "ra: its version is the date of the file");
    check(cores.find({"NES"}) != ra->path && cores.find({"SNES"}) == "", "ra: a system is never matched with it by name");

    // ---- The user's choice of a core.
    const std::string file = base + "/data/core-associations.txt";
    {
        CoreAssociations associations(file);
        associations.load();
        check(associations.chosen("GBA").empty(), "no file: nothing is chosen");
        check(associations.coreFor("GBA", "_Console/GBA", cores, builds) == "_Console/GBA", "and a system keeps its own core");

        check(associations.choose("GBA", "_Console/GBA (DB9)"), "a choice is saved");
        check(associations.coreFor("GBA", "_Console/GBA", cores, builds) == "_Console/GBA_20261024_512d970_DB9", "the system then plays with the chosen build");
        check(associations.coreFor("gba", "_Console/GBA", cores, builds) == "_Console/GBA_20261024_512d970_DB9", "the system key is matched like a folder name");
        check(associations.coreFor("SNES", "_Console/SNES", cores, builds) == "_Console/SNES", "other systems are not touched");

        check(associations.choose("NES", "_Console/NES"), "a build that is not installed can be saved...");
        check(associations.coreFor("NES", "_Console/NES_old", cores, builds) == "_Console/NES_old", "...and is ignored: the system keeps its own core");
    }
    {
        CoreAssociations again(file);
        again.load();
        check(again.chosen("GBA") == "_Console/GBA (DB9)", "a choice is still there after loading the file again");
        check(again.choose("GBA", ""), "going back to automatic is saved");
        CoreAssociations third(file);
        third.load();
        check(third.chosen("GBA").empty() && !third.chosen("NES").empty(), "and only that choice is gone");
    }
    {
        std::ofstream(file) << "something else\nGBA\t_Console/GBA (DB9)\n";
        CoreAssociations foreign(file);
        foreign.load();
        check(foreign.chosen("GBA").empty(), "a file that is not ours is not read");
    }

    // ---- A name that begins another one: GBA beside GBA_accuracy, and the shortcut MGLs of the distribution.
    {
        const std::string only = base + "/only";
        touch(only + "/_Console/GBA_20261024_512d970_DB9.rbf");
        touch(only + "/_Console/GBA2P_20261024_5237288_DB9.rbf");
        touch(only + "/_Console/GBA_accuracy_20261024_8d3c74d_DB9.rbf");
        touch(only + "/_Console/Gameboy_20261024.rbf");
        std::ofstream(only + "/_Console/Atari 2600.mgl") << "<mistergamedescription>\n\t<rbf>_Console/Atari7800</rbf>\n\t<setname>Atari2600</setname>\n</mistergamedescription>\n";
        std::ofstream(only + "/_Console/GameboyColor.mgl") << "<mistergamedescription><rbf>_Console/Gameboy</rbf><setname same_dir=\"1\">GBC</setname></mistergamedescription>";
        CoreIndex index;
        index.scan({only});
        const std::vector<CoreIndex::Build> list = index.builds();
        const CoreIndex::Build *gba = byLabel(list, "GBA (DB9)");
        const CoreIndex::Build *accuracy = byLabel(list, "GBA_accuracy (DB9)");
        check(gba && gba->path == "_Console/GBA_20261024_512d970_DB9", "GBA names its file: GBA_accuracy would win the name alone");
        check(accuracy && accuracy->path == "_Console/GBA_accuracy", "GBA_accuracy has nothing after it and keeps the short name");
        check(index.find({"GBA"}) == "_Console/GBA_20261024_512d970_DB9", "a system found as GBA starts the GBA file");
        const CoreIndex::Build *plain = byLabel(list, "Gameboy");
        check(plain && plain->path == "_Console/Gameboy", "a core nothing else begins with keeps the short name");

        check(CoreIndex::shortcutLines("_Console/Atari 2600", {only}) == "\t<rbf>_Console/Atari7800</rbf>\n\t<setname>Atari2600</setname>\n",
              "a shortcut MGL gives its rbf and set name");
        check(CoreIndex::shortcutLines("_Console/GameboyColor", {only}) == "\t<rbf>_Console/Gameboy</rbf>\n\t<setname same_dir=\"1\">GBC</setname>\n",
              "attributes of the set name stay");
        check(CoreIndex::shortcutLines("_Console/Gameboy", {only}).empty(), "a core that is no shortcut gives nothing");
        check(CoreIndex::shortcutLines("../x", {only}).empty(), "a path that leaves the folder gives nothing");
    }

    std::printf("%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
