// Host-side checks for MsuCheats: the original game's cheat file is copied under the MSU-1 version's name.
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/device/MsuCheats.h"

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}
bool has(const std::string &p) { struct stat st; return ::stat(p.c_str(), &st) == 0; }
std::string read(const std::string &p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
}  // namespace

int main() {
    check(MsuCheats::originalName("Axelay (USA) (MSU1)") == "Axelay (USA)", "tag at the end is removed");
    check(MsuCheats::originalName("Axelay (USA) [MSU-1]") == "Axelay (USA)", "square brackets and a dash");
    check(MsuCheats::originalName("Axelay (MSU 1) (USA)") == "Axelay (USA)", "tag in the middle leaves one space");
    check(MsuCheats::originalName("Super Metroid MSU_1 Edition").empty(), "no group of its own: not touched");
    check(MsuCheats::originalName("Axelay (USA)").empty(), "no tag: not touched");
    check(MsuCheats::originalName("(MSU1)").empty(), "nothing left: not touched");

    char tmpl[] = "/tmp/msu_cheats_XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    { std::ofstream(dir + "/Axelay (USA).zip", std::ios::binary) << "cheats"; }
    check(MsuCheats::link(dir, "/g/Axelay (USA) (MSU1).zip", "Axelay (USA) (MSU1).sfc") == 1, "same zip and inner name: written once");
    check(read(dir + "/Axelay (USA) (MSU1).zip") == "cheats", "copy has the original's content");
    check(MsuCheats::link(dir, "/g/Axelay (USA) (MSU1).zip", "Axelay (USA) (MSU1).sfc") == 0, "second call writes nothing");
    check(MsuCheats::link(dir, "/g/Other (USA) (MSU1).sfc", "") == 0 && !has(dir + "/Other (USA) (MSU1).zip"), "no original cheats: nothing written");
    check(MsuCheats::link(dir, "/g/Axelay (USA) (MSU1).zip", "Axelay MSU1 patched (MSU-1).sfc") == 1, "other inner name: copy named after it");
    { std::ofstream(dir + "/Axelay.zip", std::ios::binary) << "x"; }
    check(MsuCheats::link(dir, "/g/Pack.zip", "Axelay [MSU1].sfc") == 2 && has(dir + "/Axelay [MSU1].zip"), "inner name differs from the zip: its copy is written");
    { std::ofstream(dir + "/Gradius III (USA) [ABCDEF01].zip", std::ios::binary) << "crc"; }
    check(MsuCheats::link(dir, "/g/Gradius III (USA) (MSU1).sfc", "") == 1 && read(dir + "/Gradius III (USA) (MSU1).zip") == "crc", "original named with a [CRC]: found and copied");
    { std::ofstream(dir + "/Batman Returns (USA) [E87DFDF6].zip", std::ios::binary) << "bat"; }
    check(MsuCheats::link(dir, "/g/Batman Returns (USA) (MSU1).zip", "Batman Returns (USA) (MSU1)/bmr_msu1.sfc") == 2 && read(dir + "/bmr_msu1.zip") == "bat",
          "untagged file inside the tagged zip: copy named after the file");
    std::system(("rm -rf '" + dir + "'").c_str());

    if (failures) { std::printf("\n%d FAILURE(S)\n", failures); return 1; }
    std::printf("\nall checks passed\n");
    return 0;
}
