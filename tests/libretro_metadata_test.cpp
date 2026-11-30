// Host-side checks for LibretroMetadata: reading the libretro-database field files, merging them into one cache file per
// system, and finding a game by its title. No network: the field files are written here.
//
// Build and run:  make -C tests

#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <unistd.h>

#include "../src/device/LibretroMetadata.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-58s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

void write(const std::string &path, const std::string &text) { std::ofstream(path) << text; }

}  // namespace

int main() {
    const std::string dir = "/tmp/mister-gui-metadata-test";
    system(("rm -rf " + dir + " && mkdir -p " + dir).c_str());

    write(dir + "/developer.dat",
          "clrmamepro (\n\tname \"Nintendo - Super Nintendo Entertainment System\"\n)\n\n"
          "game (\n\tcomment \"Super Mario World (USA)\"\n\tdeveloper \"Nintendo EAD\"\n\trom ( crc B19ED489 )\n)\n\n"
          "game (\n\tcomment \"Super Mario World (Europe)\"\n\tdeveloper \"Other\"\n\trom ( crc 00000000 )\n)\n\n"
          "game (\n\tcomment \"3x3 Eyes - Juuma Houkan (Japan)\"\n\tdeveloper \"Banpresto\"\n\trom ( crc 11111111 )\n)\n");
    write(dir + "/users.dat",
          "game (\n\tcomment \"Super Mario World (USA)\"\n\tusers 2\n\trom ( crc B19ED489 )\n)\n");
    write(dir + "/year.dat",
          "game (\n\tcomment \"Super Mario World (USA)\"\n\treleaseyear \"1990\"\n\trom ( crc B19ED489 )\n)\n");

    std::map<std::string, std::string> developer, users, year;
    check(LibretroMetadata::parseDat(dir + "/developer.dat", "developer", developer) == 2, "two titles in the developer file");
    check(developer["supermarioworld"] == "Nintendo EAD", "the first entry of a title wins");
    check(LibretroMetadata::parseDat(dir + "/users.dat", "users", users) == 1, "an unquoted value is read");
    check(users["supermarioworld"] == "2", "players value");
    LibretroMetadata::parseDat(dir + "/year.dat", "releaseyear", year);
    check(LibretroMetadata::parseDat(dir + "/missing.dat", "developer", year) == 0, "a missing file gives nothing");

    std::vector<std::map<std::string, std::string>> byField(LibretroMetadata::fields().size());
    byField[0] = developer;
    byField[3] = year;
    byField[4] = users;
    check(LibretroMetadata::writeCache(dir + "/SNES.tsv", byField), "the cache file is written");
    check(!LibretroMetadata::writeCache(dir + "/none.tsv", std::vector<std::map<std::string, std::string>>(5)),
          "no values writes no file");
    check(access((dir + "/none.tsv").c_str(), F_OK) != 0, "and leaves none behind");

    LibretroMetadata meta;
    check(meta.load(dir + "/SNES.tsv"), "the cache file loads");
    check(!LibretroMetadata().load(dir + "/absent.tsv"), "a missing cache does not load");
    GameMeta m;
    check(meta.lookup("Super Mario World (USA) [!]", m), "a title is found, brackets ignored");
    check(m.developer == "Nintendo EAD" && m.year == "1990" && m.players == "2", "developer, year and players");
    check(m.publisher.empty() && m.genre.empty(), "fields that were not in a file stay empty");
    check(meta.lookup("3x3 Eyes: Juuma Houkan", m) && m.developer == "Banpresto", "punctuation does not matter");
    check(!meta.lookup("Not A Game", m), "an unknown title is not found");
    check(LibretroMetadata::datUrl("genre", "Nintendo - Super Nintendo Entertainment System") ==
              "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/genre/"
              "Nintendo%20-%20Super%20Nintendo%20Entertainment%20System.dat",
          "the download address is percent-encoded");

    std::printf("\n%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
