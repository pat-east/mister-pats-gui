// Host-side checks for src/device/ExtraCoreChecks.*: whether one game of an Extra core can be played at all (core, ROM set with CRCs,
// hard disk image where needed), checked like the Arcade scan does. Build and run:  make -C tests

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "../src/device/Archive.h"
#include "../src/device/ExtraCoreChecks.h"

using namespace extracores;

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
void writeFile(const std::string &path, const std::string &content) {
    std::string cmd = "mkdir -p '" + path.substr(0, path.rfind('/')) + "'";
    (void)!system(cmd.c_str());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << content;
}

void writeU16(std::string &buf, uint16_t v) {
    buf += char(v & 0xFF);
    buf += char((v >> 8) & 0xFF);
}

void writeU32(std::string &buf, uint32_t v) {
    buf += char(v & 0xFF);
    buf += char((v >> 8) & 0xFF);
    buf += char((v >> 16) & 0xFF);
    buf += char((v >> 24) & 0xFF);
}

// Central directory plus end record only — Archive::list() never reads local headers or
// compressed data, so that is all a fixture needs. See archive_test.cpp for the same approach.
std::string buildFakeZip(const std::vector<ArchiveEntry> &entries) {
    std::string central;
    for (const ArchiveEntry &e : entries) {
        central += std::string("PK\x01\x02", 4);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU32(central, e.crc32);
        writeU32(central, 0);
        writeU32(central, 0);
        writeU16(central, uint16_t(e.name.size()));
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU16(central, 0);
        writeU32(central, 0);
        writeU32(central, 0);
        central += e.name;
    }

    std::string eocd;
    eocd += std::string("PK\x05\x06", 4);
    writeU16(eocd, 0);
    writeU16(eocd, 0);
    writeU16(eocd, uint16_t(entries.size()));
    writeU16(eocd, uint16_t(entries.size()));
    writeU32(eocd, uint32_t(central.size()));
    writeU32(eocd, 0);
    writeU16(eocd, 0);

    return central + eocd;
}


const char *kMra = R"MRA(<misterromdescription>
  <name>Demo Game</name>
  <year>1994</year>
  <rbf>Demo</rbf>
  <rom index="0"><part>00</part></rom>
  <rom index="1" zip="demo.zip">
    <part name="prog.u1" crc="11111111"/>
    <part name="prog.u2" crc="22222222"/>
  </rom>
  <file type="s" index="0" path="demo.img" delay="0"/>
</misterromdescription>
)MRA";

Game demo(bool withDisk) {
    Game g;
    g.id = "demo";
    g.title = "Demo Game";
    g.mra = "_Arcade/Demo Game.mra";
    g.romZip = "demo.zip";
    g.romFolder = "games/mame";
    if (withDisk) {
        g.diskImage = "demo.img";
        g.diskFolder = "games/demo";
    }
    return g;
}

}  // namespace

int main() {
    const std::string root = "../build/tests/extra_checks_" + std::to_string(getpid());
    const std::string sd = root + "/sd", usb = root + "/usb0";
    (void)!system(("rm -rf '" + root + "'").c_str());
    const std::vector<std::string> order = {usb, sd};   // MiSTer's order: USB first, the SD card last

    GameCheck c = checkGame(demo(true), sd, order);
    check(!c.mraPresent && !c.ready() && c.status() == "Not installed", "nothing installed: Not installed");

    writeFile(sd + "/_Arcade/Demo Game.mra", kMra);
    c = checkGame(demo(true), sd, order);
    check(c.mraPresent && !c.coreFound && c.status() == "Needs to be installed again", "the MRA without its core: the game needs to be installed again");

    writeFile(sd + "/_Arcade/cores/Arcade-Demo_20261101.rbf", "core");
    c = checkGame(demo(true), sd, order);
    check(c.coreFound && c.coreFile == "Arcade-Demo_20261101.rbf", "the core is resolved as the arcade loader does");
    check(c.status() == "Needs games/mame/demo.zip", "no ROM set: the status names the file and where it goes");

    writeFile(sd + "/games/mame/demo.zip", buildFakeZip({{"prog.u1", 0xDEADBEEF}, {"prog.u2", 0x22222222}}));
    c = checkGame(demo(true), sd, order);
    check(c.romFound && !c.romCrcOk && c.status() == "ROM set does not match: games/mame/demo.zip", "a ROM set with a wrong CRC does not count");

    writeFile(sd + "/games/mame/demo.zip", buildFakeZip({{"prog.u1", 0x11111111}, {"prog.u2", 0x22222222}}));
    c = checkGame(demo(true), sd, order);
    check(c.romFound && c.romCrcOk && c.diskNeeded && !c.ready(), "ROM set complete, but the disk image is still missing: not ready");
    check(c.status() == "Needs games/demo/demo.img" && c.diskTarget() == "games/demo/demo.img", "the status names the image, its name and its folder");

    writeFile(sd + "/games/demo/demo.chd", "chd");
    c = checkGame(demo(true), sd, order);
    check(c.chdFound && !c.diskFound && !c.ready(), "a CHD is not enough");
    check(c.status() == "Needs games/demo/demo.img, not the CHD", "the status names the raw image and says the CHD is not enough");

    writeFile(sd + "/games/demo/demo.img", "raw");
    c = checkGame(demo(true), sd, order);
    check(c.diskFound && c.ready() && c.status() == "Ready", "everything there: Ready");

    c = checkGame(demo(false), sd, order);
    check(!c.diskNeeded && c.ready() && c.diskTarget().empty(), "a game without a disk image needs none");

    // MiSTer searches USB before the SD card: a set on a USB drive counts, and so does an image there
    (void)!system(("rm -rf '" + sd + "/games'").c_str());
    c = checkGame(demo(true), sd, order);
    check(!c.ready(), "removing the SD card's game files: not ready");
    writeFile(usb + "/games/mame/demo.zip", buildFakeZip({{"prog.u1", 0x11111111}, {"prog.u2", 0x22222222}}));
    writeFile(usb + "/games/demo/demo.img", "raw");
    c = checkGame(demo(true), sd, order);
    check(c.ready(), "ROM set and image on a USB drive count (MiSTer's own search order)");

    // A game below its own top-level folder resolves its core in that folder's cores/, whatever _Arcade/cores holds (the official cores)
    {
        Game g = demo(true);
        g.mra = "_Extra/Demo Game.mra";
        writeFile(sd + "/_Extra/Demo Game.mra", kMra);
        writeFile(sd + "/_Arcade/cores/Arcade-Demo_20269999.rbf", "an official core, newer");
        c = checkGame(g, sd, order);
        check(!c.coreFound, "own folder: an official core with the same name is not used");
        writeFile(sd + "/_Extra/cores/Demo_20261101.rbf", "extra core");
        c = checkGame(g, sd, order);
        check(c.coreFound && c.coreFile == "Demo_20261101.rbf", "own folder: the core of _Extra/cores is used, with its original name");
        Game inner = demo(true);   // the same MRA in _Arcade still finds the official one
        c = checkGame(inner, sd, order);
        check(c.coreFound && c.coreFile == "Arcade-Demo_20269999.rbf", "the _Arcade game still resolves in _Arcade/cores (the newest there)");
        // a subfolder of _Arcade shares _Arcade/cores
        Game sub = demo(true);
        sub.mra = "_Arcade/_Extra/Demo Game.mra";
        writeFile(sd + "/_Arcade/_Extra/Demo Game.mra", kMra);
        c = checkGame(sub, sd, order);
        check(c.coreFound && c.coreFile == "Arcade-Demo_20269999.rbf", "a subfolder of _Arcade does not get a cores folder of its own");
    }

    (void)!system(("rm -rf '" + root + "'").c_str());
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
