// Host-side checks for LaunchBoxMetadata: the zip is made here (a Metadata.xml deflated into a minimal archive), read in blocks,
// reduced to one file per system, and the files are read back by title. No network.
//
// Build and run:  make -C tests

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/device/LaunchBoxMetadata.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-66s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

void put16(std::string &s, uint16_t v) { s += char(v & 0xFF); s += char(v >> 8); }
void put32(std::string &s, uint32_t v) { for (int i = 0; i < 4; ++i) s += char((v >> (8 * i)) & 0xFF); }

// A zip with one deflated entry, as the operator's archive has (sizes in the local header, a central directory at the end).
std::string makeZip(const std::string &name, const std::string &data) {
    z_stream zs{};
    deflateInit2(&zs, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    std::string packed(deflateBound(&zs, uLong(data.size())), '\0');
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.data()));
    zs.avail_in = uInt(data.size());
    zs.next_out = reinterpret_cast<Bytef *>(&packed[0]);
    zs.avail_out = uInt(packed.size());
    deflate(&zs, Z_FINISH);
    packed.resize(packed.size() - zs.avail_out);
    deflateEnd(&zs);
    const uint32_t crc = uint32_t(crc32(0, reinterpret_cast<const Bytef *>(data.data()), uInt(data.size())));

    std::string zip;
    put32(zip, 0x04034b50); put16(zip, 20); put16(zip, 0); put16(zip, 8); put16(zip, 0); put16(zip, 0);
    put32(zip, crc); put32(zip, uint32_t(packed.size())); put32(zip, uint32_t(data.size()));
    put16(zip, uint16_t(name.size())); put16(zip, 0);
    zip += name;
    zip += packed;
    const uint32_t centralOffset = uint32_t(zip.size());
    std::string central;
    put32(central, 0x02014b50); put16(central, 20); put16(central, 20); put16(central, 0); put16(central, 8); put16(central, 0); put16(central, 0);
    put32(central, crc); put32(central, uint32_t(packed.size())); put32(central, uint32_t(data.size()));
    put16(central, uint16_t(name.size())); put16(central, 0); put16(central, 0); put16(central, 0); put16(central, 0);
    put32(central, 0); put32(central, 0);
    central += name;
    zip += central;
    put32(zip, 0x06054b50); put16(zip, 0); put16(zip, 0); put16(zip, 1); put16(zip, 1);
    put32(zip, uint32_t(central.size())); put32(zip, centralOffset); put16(zip, 0);
    return zip;
}

void write(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary) << text; }

std::string game(const std::string &id, const std::string &name, const std::string &platform, const std::string &rating,
                 const std::string &votes, const std::string &genres = "Action; Platform") {
    return "  <Game>\n    <Name>" + name + "</Name>\n    <ReleaseDate>1994-03-19</ReleaseDate>\n    <Overview>Text &amp; more\n\nlines</Overview>\n"
           "    <MaxPlayers>2</MaxPlayers>\n    <DatabaseID>" + id + "</DatabaseID>\n    <CommunityRating>" + rating + "</CommunityRating>\n"
           "    <Platform>" + platform + "</Platform>\n    <CommunityRatingCount>" + votes + "</CommunityRatingCount>\n    <Genres>" + genres +
           "</Genres>\n    <Developer>Dev &amp; Co</Developer>\n    <Publisher>Pub</Publisher>\n  </Game>\n";
}

}  // namespace

int main() {
    const std::string dir = "/tmp/mister-gui-launchbox-test";
    system(("rm -rf " + dir + " && mkdir -p " + dir).c_str());
    const std::string snes = "Super Nintendo Entertainment System", gb = "Nintendo Game Boy";

    std::string xml = "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n  <Platform>\n    <Name>x</Name>\n  </Platform>\n";
    xml += game("1", "Legend of Zelda: A Link to the Past, The", snes, "4.7411", "1399");
    xml += game("2", "Dungeons &amp; Dragons", snes, "3.5", "5");              // too few votes does not matter here: the adapter decides
    xml += game("3", "Super Mario World", snes, "0", "0");                      // no votes: no rating
    xml += game("4", "Tetris", gb, "4.2", "800", "Puzzle");
    xml += game("5", "Halo", "Windows", "4.5", "5000");                         // not a wanted platform
    xml += game("6", "Duplicate", snes, "3.0", "10");
    xml += game("7", "Duplicate", snes, "4.0", "90");                           // more votes: this one is kept
    xml += "  <GameImage>\n    <DatabaseID>1</DatabaseID>\n    <FileName>a.jpg</FileName>\n  </GameImage>\n";
    xml += "  <GameAlternateName>\n    <AlternateName>Zelda 3</AlternateName>\n    <DatabaseID>1</DatabaseID>\n  </GameAlternateName>\n";
    xml += "  <GameAlternateName>\n    <AlternateName>Zelda no Densetsu - Kamigami no Triforce</AlternateName>\n    <DatabaseID>1</DatabaseID>\n  </GameAlternateName>\n";
    xml += "  <GameAlternateName>\n    <AlternateName>\xE3\x82\xBC\xE3\x83\xAB\xE3\x83\x80</AlternateName>\n    <DatabaseID>1</DatabaseID>\n  </GameAlternateName>\n";
    xml += "  <GameAlternateName>\n    <AlternateName>Halo CE</AlternateName>\n    <DatabaseID>5</DatabaseID>\n  </GameAlternateName>\n";
    // Enough games to cross many 256 KiB blocks: a block boundary cuts some element in half.
    const int filler = 3000;
    for (int i = 0; i < filler; ++i) xml += game(std::to_string(1000 + i), "Filler " + std::to_string(i), snes, "3.1", "40");
    xml += "</LaunchBox>\n";
    write(dir + "/Metadata.zip", makeZip("Metadata.xml", xml));

    std::map<std::string, std::vector<std::string>> wanted = {{snes, {"SNES"}}, {gb, {"GAMEBOY", "GAMEBOY2P"}}};
    LaunchBoxMetadata::Import import;
    check(import.begin(dir + "/Metadata.zip", wanted), "the archive opens");
    int steps = 0;
    while (import.step()) ++steps;
    check(!import.failed(), "it reads to the end without an error");
    check(steps > 4, "it takes several blocks");
    check(import.finish(dir + "/out"), "the files are written");
    check(import.gamesSeen() == size_t(7 + filler), "every game is seen once, across block boundaries");
    check(import.systems() == 3, "SNES, GAMEBOY and GAMEBOY2P have a file");
    check(import.games() == size_t(6 + filler), "games of unwanted platforms are not kept");
    check(import.rewritten() == 4, "three metadata files and the SNES names file were written");

    LaunchBoxMetadata snesMeta;
    check(snesMeta.load(dir + "/out/SNES.tsv"), "the SNES file loads");
    GameMeta m;
    check(snesMeta.lookup("Legend of Zelda, The - A Link to the Past (USA)", m), "a title with the article elsewhere is found");
    check(m.rating == "4.74" && m.ratingVotes == "1399", "rating and votes come with it");
    check(m.genre == "Action", "only the first genre is kept");
    check(m.developer == "Dev & Co" && m.publisher == "Pub", "entities in names are decoded");
    check(m.year == "1994" && m.players == "2", "year and players");
    check(snesMeta.lookup("Zelda 3", m), "an alternate name finds the game");
    check(snesMeta.lookup("Dungeons & Dragons (Europe)", m), "an ampersand title matches its file name");
    check(snesMeta.lookup("Super Mario World (USA)", m) && m.rating.empty() && !m.developer.empty(), "a game without votes has facts but no rating");
    check(snesMeta.lookup("Duplicate", m) && m.ratingVotes == "90", "of two entries the one with more votes is kept");
    check(!snesMeta.lookup("Halo", m), "a game of another platform is not in the file");
    check(!snesMeta.lookup("Nothing Like This", m), "an unknown title is not found");
    LaunchBoxMetadata gbMeta, gb2Meta;
    check(gbMeta.load(dir + "/out/GAMEBOY.tsv") && gb2Meta.load(dir + "/out/GAMEBOY2P.tsv"), "two systems of one platform both get a file");
    check(gbMeta.lookup("Tetris (World)", m) && m.genre == "Puzzle", "a Game Boy title is found");
    check(LaunchBoxMetadata::key("7th Saga, The (USA)") == LaunchBoxMetadata::key("The 7th Saga"), "articles and brackets do not matter");

    LaunchBoxMetadata::Names names;
    check(names.load(LaunchBoxMetadata::namesFile(dir + "/out", "SNES")), "the names file loads");
    const std::vector<std::string> alternates = names.alternatesOf("Legend of Zelda, The - A Link to the Past (USA)");
    check(alternates.size() == 2 && alternates[0] == "Zelda 3" && alternates[1] == "Zelda no Densetsu - Kamigami no Triforce",
          "a ROM title gets the game's other names, the title itself and a non-Latin name left out");
    check(names.alternatesOf("Zelda 3").size() == 2, "...from any of its names");
    check(names.alternatesOf("Super Mario World").empty() && names.alternatesOf("Unknown").empty(), "a game without other names has none");

    // A second import of the same archive changes nothing on the card.
    LaunchBoxMetadata::Import again;
    again.begin(dir + "/Metadata.zip", wanted);
    while (again.step()) {}
    check(again.finish(dir + "/out") && again.rewritten() == 0, "an unchanged result leaves the files alone");

    // Damaged archives fail cleanly.
    LaunchBoxMetadata::Import bad;
    write(dir + "/bad.zip", "this is not a zip file at all, only some text that is longer than a record");
    check(!bad.begin(dir + "/bad.zip", wanted) && bad.failed(), "a file that is no archive is refused");
    std::string zip = makeZip("Metadata.xml", xml);
    write(dir + "/cut.zip", zip.substr(0, zip.size() / 2));
    LaunchBoxMetadata::Import cut;
    check(!cut.begin(dir + "/cut.zip", wanted), "a cut archive (no directory) is refused");
    LaunchBoxMetadata::Import other;
    write(dir + "/other.zip", makeZip("Other.xml", xml));
    check(!other.begin(dir + "/other.zip", wanted), "an archive without Metadata.xml is refused");
    check(!other.begin(dir + "/missing.zip", wanted), "a missing file is refused");

    check(LaunchBoxMetadata::platformFor("SNES") == snes && LaunchBoxMetadata::platformFor("snes") == snes, "SNES maps to its platform, any case");
    check(LaunchBoxMetadata::platformFor("PSX") == "Sony Playstation", "PSX maps to PlayStation");
    check(LaunchBoxMetadata::platformFor("NoSuchSystem").empty(), "an unknown system has none");

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
