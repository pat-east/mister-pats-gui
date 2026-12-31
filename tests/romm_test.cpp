// Host-side checks for the RomM source (src/device/RommSettings.h, RommIndex.h, GameFacts.h): which server addresses are taken, the
// settings file, how a RomM answer is read, and how a game is found by its file name.
//
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>

#include "../src/device/GameFacts.h"
#include "../src/device/MiniJson.h"
#include "../src/device/RommIndex.h"
#include "../src/device/RommPlatforms.h"
#include "../src/device/RommSettings.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string url(const std::string &text) {
    std::string out, error;
    return RommSettings::normalizeUrl(text, out, error) ? out : "!" + error;
}

bool refused(const std::string &text) { return url(text)[0] == '!'; }

}  // namespace

int main() {
    using namespace RommSettings;

    // ---- the server address
    check(url("http://192.168.1.20:8080/") == "http://192.168.1.20:8080", "a home address with http and a port is taken, the slash dropped");
    check(url("192.168.1.20:8080") == "http://192.168.1.20:8080", "no scheme on a home address: http");
    check(url("romm.example.com") == "https://romm.example.com", "no scheme on an Internet name: https");
    check(url("HTTPS://RomM.Example.com/romm/") == "https://romm.example.com/romm", "scheme and name lower case, a base path kept");
    check(url("http://nas:8080/api") == "http://nas:8080", "a copied API link: the server before /api");
    check(url("  http://romm.local  ") == "http://romm.local", "spaces around are dropped; .local is the home network");
    check(url("") == "", "empty removes the server");
    check(refused("http://romm.example.com"), "plain http to an Internet name is refused");
    check(refused("ftp://nas"), "another scheme is refused");
    check(refused("http://user:pw@nas"), "a login inside the address is refused");
    check(refused("http://nas:99999"), "a port above 65535 is refused");
    check(refused("http://nas/x?y=1"), "a query is refused");
    check(refused("http://na s"), "a space in the name is refused");
    check(refused("http://nas'x"), "a quote in the name is refused");

    check(privateHost("10.0.0.5") && privateHost("172.20.1.1") && privateHost("192.168.0.1") && privateHost("127.0.0.1"), "private IPv4 ranges");
    check(privateHost("100.101.102.103"), "100.64/10 (Tailscale) counts as the home network");
    check(!privateHost("172.32.0.1") && !privateHost("8.8.8.8") && !privateHost("100.128.0.1"), "public IPv4 is not");
    check(privateHost("nas") && privateHost("romm.lan") && privateHost("box.home.arpa"), "short names and home suffixes");
    check(!privateHost("example.com") && !privateHost("evil.local.example.com"), "an Internet name is not, even with .local inside it");

    // ---- the settings file
    char templ[] = "/tmp/romm_test_XXXXXX";
    if (!mkdtemp(templ)) return 1;
    const std::string dir = templ;
    const std::string file = dir + "/romm-settings.ini";
    check(!load(file).configured(), "no file: not configured");
    check(save("ROMM_URL", "http://nas:8080", file), "the address is saved into a new file");
    check(save("ROMM_PASSWORD", "pa\"ss\\word", file), "a password with a quote and a backslash is saved");
    check(!save("ROMM_OTHER", "x", file), "an unknown key is refused");
    check(!save("ROMM_USER", "a\nb", file), "a line break is refused");
    RommCredentials c = load(file);
    check(c.url == "http://nas:8080" && c.password == "pa\"ss\\word", "both come back as they were");
    check(!c.configured(), "a password without a user name is no login");
    check(save("ROMM_USER", "alice", file) && load(file).configured(), "with the user name it is");
    check(save("ROMM_TOKEN", "rmm_abc", file) && load(file).token == "rmm_abc", "a token is kept too");
    check(save("ROMM_URL", "http://example.com", file) && load(file).url.empty(), "an address edited into an unusable one counts as none");

    // ---- one item of GET /api/roms
    const char *answer = R"({"items":[
      {"id": 42, "fs_name": "Super Mario World (USA).sfc", "name": "Super Mario World",
       "summary": "Mario &amp; Luigi<br>go to Dinosaur Land.",
       "path_cover_large": "/assets/romm/resources/roms/1/42/cover/big.png?ts=2025-01-01 10:00:00",
       "metadatum": {"genres": ["Platform", "Adventure", "Platform", "Action"], "developers": ["Nintendo EAD"], "publishers": ["Nintendo"],
                     "player_count": "1-2", "first_release_date": 658454400000, "average_rating": 91.5}},
      {"id": 7, "fs_name": "Dr. Mario (World).zip", "url_cover": "https://images.igdb.com/igdb/image/upload/t_cover_big/x.jpg",
       "metadatum": {"genres": [], "companies": ["Nintendo R&D1"], "first_release_date": 640483200}},
      {"id": 9, "name": "no file"}
    ]})";
    JsonValue json;
    std::string error;
    check(parseJson(answer, json, error), "the sample answer parses");
    std::vector<RommIndex::Entry> entries;
    for (const JsonValue &rom : json["items"].items) {
        RommIndex::Entry e;
        if (RommIndex::fromJson(rom, e)) entries.push_back(e);
    }
    check(entries.size() == 2, "an item without a file name is skipped");
    if (entries.size() == 2) {
        const RommIndex::Entry &smw = entries[0];
        check(smw.id == 42 && smw.fileName == "Super Mario World (USA).sfc", "id and file name");
        check(smw.overview == "Mario & Luigi\ngo to Dinosaur Land.", "the summary is made plain");
        check(smw.meta.genre == "Platform, Adventure", "two genres, no repeat");
        check(smw.meta.developer == "Nintendo EAD" && smw.meta.publisher == "Nintendo", "developer and publisher");
        check(smw.meta.players == "1-2" && smw.meta.year == "1990", "players, and the year from milliseconds");
        check(smw.meta.rating == "4.6", "a rating of 91.5 of 100 is 4.6 stars");
        check(smw.cover.compare(0, 23, "/assets/romm/resources/") == 0, "the cover on the server");
        const RommIndex::Entry &dr = entries[1];
        check(dr.meta.developer == "Nintendo R&D1", "without developers, the first company");
        check(dr.meta.year == "1990", "a date in seconds (older servers) gives the year too");
        check(dr.meta.rating.empty(), "no rating: none");
        check(dr.cover.compare(0, 8, "https://") == 0, "without a cover on the server, the provider's https copy");
    }

    // ---- the index file and finding a game by its file name
    const std::string index = RommIndex::cacheFile(dir, "SNES");
    check(RommIndex::write(index, entries), "the index is written");
    RommIndex loaded;
    check(loaded.load(index) && loaded.size() == 2, "and read back");
    const RommIndex::Entry *found = loaded.find("/media/fat/games/SNES/Super Mario World (USA).sfc");
    check(found && found->id == 42 && found->overview == entries[0].overview, "found by its file name, the text intact");
    check(loaded.find("/media/usb0/games/SNES/super mario world (usa).SFC") != nullptr, "case does not matter");
    check(loaded.find("/media/fat/games/SNES/Super Mario World (USA).zip") != nullptr, "the same name with another extension");
    found = loaded.find("/media/fat/games/NES/Dr. Mario (World).zip/Dr. Mario (World).nes");
    check(found && found->id == 7, "a file inside a zip: by the zip's name or its own");
    check(loaded.find("/media/fat/games/SNES/Super Mario World (Europe).sfc") == nullptr, "another region's file is another game");
    check(RommIndex::stemKey("Dr. Mario") == "dr. mario", "a dot inside a title is no extension");

    // ---- which system a platform is
    {
        using rommplatforms::sameSystem;
        const std::vector<rommplatforms::System> mine = {{"NES", "NES"}, {"Amiga", "Amiga"}, {"MinimigUSERIO2", "MinimigUSERIO2"}, {"GBA", "Game Boy Advance"},
                                                         {"GBA_accuracy", "GBA_accuracy"}, {"GBC", "Game Boy Color"}, {"Oddball", "Oddball"}};
        using Systems = std::vector<size_t>;
        check(rommplatforms::systemsFor({"sms", "Sega Master System/Mark III"}, 300, {{1, 17}, {0, 4}}, mine).empty(), "a platform without a system goes nowhere, whatever names match");
        check(rommplatforms::systemsFor({"supergrafx", "PC Engine SuperGrafx"}, 1, {{0, 1}}, mine).empty(), "one game of the same name is no proof");
        check(rommplatforms::systemsFor({"amiga", "Amiga"}, 3000, {{0, 2900}, {1, 40}, {2, 30}}, mine) == (Systems{1, 2}), "the name decides, not the number of games");
        check(rommplatforms::systemsFor({"gba", "Game Boy Advance"}, 1700, {{3, 1700}, {4, 1700}, {5, 9}}, mine) == (Systems{3, 4}), "both cores of a system get its games");
        check(rommplatforms::systemsFor({"famicom", "Family Computer"}, 2846, {{0, 2846}}, mine) == Systems{0}, "the Famicom is the NES");
        check(rommplatforms::systemsFor({"thing", "A Thing"}, 100, {{6, 60}, {0, 5}}, mine) == Systems{6}, "an unknown name: the system with most of its games");
        check(sameSystem({"atari7800"}, "ATARI7800", "Atari 7800") && sameSystem({"philips-cd-i", "Philips CD-i"}, "CD-i", "CD-i") && sameSystem({"psx", "PlayStation"}, "PSX_DualSDRAM", "PSX_DualSDRAM") &&
              sameSystem({"neogeoaes", "Neo Geo AES"}, "NeoGeo_24MHz_cpu_only", "NeoGeo_24MHz_cpu_only") && sameSystem({"rca-studio-ii", "RCA Studio II"}, "Studio-II", "Studio II") &&
              sameSystem({"dos", "DOS"}, "AO486", "PC (486)") && sameSystem({"lynx", "Atari Lynx"}, "AtariLynx", "Atari Lynx") && sameSystem({"gb", "Game Boy"}, "GAMEBOY", "Game Boy"), "the names of systems and cores");
        check(!sameSystem({"gb", "Game Boy"}, "GBC", "Game Boy Color") && !sameSystem({"neogeoaes"}, "NeoGeo-CD", "Neo Geo CD") && !sameSystem({"nes"}, "SNES", "SNES"), "and not their neighbours");
    }

    // ---- PC (486): RomM knows the folder the MGL mounts, not the MGL
    using Folders = std::vector<std::string>;
    check(RommIndex::mountedFolders("<file index=\"2\" path=\"media/dune 2/dune 2.vhd\"/><file path=\"media/dune 2/dune 2.chd\"/>") == Folders{"dune 2"},
          "the folder of an MGL's files, once");
    check(RommIndex::mountedFolders("path=\"media/joe &amp; mac/a.vhd\" path='/media/fat/games/AO486/Media/Orpheo&apos;s/b.chd'") ==
          (Folders{"joe & mac", "Orpheo's"}), "entities, single quotes and a full path");
    check(RommIndex::mountedFolders("path=\"media/a.vhd\" path=\"drv/x/a.vhd\" path=\"media/cut").empty(), "no folder: none");
    const std::string dune = dir + "/Dune II.mgl", keen = dir + "/Lemmings.mgl", more = dir + "/Lemmings - Oh No More!.mgl";
    std::ofstream(dune) << "<file path=\"media/dune 2/dune 2.vhd\"/>";
    std::ofstream(keen) << "<file path=\"media/lemmings 1/l.vhd\"/>";
    std::ofstream(more) << "<file path=\"media/lemmings 1/l.vhd\"/>";
    RommGameList games;
    games.add(0, "/media/fat/games/SNES/Lemmings 1.sfc");
    for (const std::string &path : {dune, keen, more}) games.add(1, path);
    RommIndex::Entry rom;
    rom.fileName = "Dune 2";
    rom.id = 5;
    std::vector<RommGameList::Match> matches = games.match(rom);
    check(matches.size() == 1 && matches[0].system == 1, "a folder on the server finds the MGL's system");
    std::vector<RommIndex::Entry> pc;
    for (const auto &m : matches) pc.insert(pc.end(), m.entries.begin(), m.entries.end());
    rom.fileName = "lemmings 1";
    rom.id = 6;
    matches = games.match(rom);
    check(matches.size() == 2, "a name another system has too matches both");
    for (const auto &m : matches) if (m.system == 1) pc.insert(pc.end(), m.entries.begin(), m.entries.end());
    rom.fileName = "unknown";
    check(games.match(rom).empty(), "a folder no MGL mounts: no match");
    RommIndex pcIndex;
    check(RommIndex::write(index, pc) && pcIndex.load(index), "the PC (486) index is written and read");
    found = pcIndex.find(dune);
    check(found && found->id == 5, "Dune II.mgl is found as the server's dune 2");
    found = pcIndex.find(more);
    check(found && found->id == 6 && pcIndex.find(keen) && pcIndex.find(keen)->id == 6, "two MGLs on one folder: both found");
    for (const std::string &path : {dune, keen, more}) unlink(path.c_str());

    // ---- RomM's facts before libretro's and LaunchBox's
    GameMeta merged;
    merged.developer = "Libretro Dev";
    merged.genre = "Platformer";
    merged.rating = "4.2";
    merged.ratingVotes = "300";
    GameMeta romm;
    romm.developer = "Nintendo EAD";
    romm.rating = "4.6";
    gamefacts::preferRomm(romm, merged);
    check(merged.developer == "Nintendo EAD" && merged.genre == "Platformer", "RomM's value wins, the others fill what it lacks");
    check(merged.rating == "4.6" && merged.ratingVotes.empty(), "its rating replaces the voted one, without a vote count");

    unlink(index.c_str());
    unlink(file.c_str());
    rmdir(dir.c_str());
    std::printf("\n%s\n", failures ? "SOME CHECKS FAILED" : "all RomM checks passed");
    return failures ? 1 : 0;
}
