// Host-side checks for MiSTer's binary `.map` button-mapping format (v4, v3 read as a fallback) and for the controller
// id the file name is built from — see docs/CONTROLLER.md, "The .map file" and "controller_unique_mapping in detail", for
// what this reproduces. A read-modify-write bug
// here produces a file that looks well-formed but silently maps the wrong button, which is
// exactly the failure mode this test is meant to catch before a real pad ever sees it.
//
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

#include "../src/device/ControllerId.h"
#include "../src/device/ControllerMap.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-58s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

const char *kDir = "/tmp/controller_map_test_inputs";

} // namespace

int main() {
    std::string cmd = "rm -rf '" + std::string(kDir) + "'";
    system(cmd.c_str());

    check(ControllerId::idstr(0x045e, 0x02a1) == "045e_02a1",
          "idstr formats vendor_product as lower-case, zero-padded hex");

    check(ControllerMap::pathFor("045e_02a1", kDir) ==
             std::string(kDir) + "/input_045e_02a1_v4.map",
          "pathFor builds MiSTer's own input_<idstr>_v4.map name");

    // The unique-mapping id: the numbers come from the same djb2 hash the Main uses, computed independently.
    {
        ControllerId::Pad pad;
        pad.vendor = 0x2563; pad.product = 0x0575; pad.name = "SWITCH CO.,LTD. Retro-bit Controller";
        pad.phys = "usb-ffb40000.usb-1.6/input0"; pad.uniq = "GH-SP-5027-1 A2";
        ControllerId::UniqueSetting off, all, one, other;
        ControllerId::addUniqueEntry(all, "1");
        ControllerId::addUniqueEntry(one, "0x25630575");
        ControllerId::addUniqueEntry(other, "0x045e02a1");
        check(ControllerId::idstr(pad, off) == "2563_0575", "without the option the id is <vid>_<pid>");
        check(ControllerId::idstr(pad, all) == "2563_0575_b079afac", "option 1: the hash of port and Uniq is appended");
        check(ControllerId::idstr(pad, one) == "2563_0575_b079afac", "option 0xVVVVPPPP: only that model gets the hash");
        check(ControllerId::idstr(pad, other) == "2563_0575", "option for another model: this one stays plain");
        pad.uniq.clear();
        check(ControllerId::idstr(pad, all) == "2563_0575_2ba2c227", "an empty Uniq: the port alone makes the hash");
        pad.phys = "usb-ffb40000.usb-1.3/input0";
        check(ControllerId::idstr(pad, all) != "2563_0575_2ba2c227", "another port gives another id");
        pad.phys.clear(); pad.uniq = "GH-SP-5027-1 A2";
        check(ControllerId::idstr(pad, all) == "2563_0575_b0ef79bb", "no Phys (Bluetooth): the Uniq text alone");
        ControllerId::UniqueSetting stops;
        ControllerId::addUniqueEntry(stops, "0");
        ControllerId::addUniqueEntry(stops, "1");
        check(!ControllerId::isUnique(0x2563, 0x0575, stops), "a 0 entry ends the list");

        ControllerId::Pad snac;
        snac.vendor = 0x303A; snac.product = 0x83F7; snac.uniq = "mode 1/a:b*c";
        check(ControllerId::baseIdstr(snac) == "303a_83f7_mode_1_a_b_c", "adapters named by Uniq: the text with / space : * as _");
        snac.uniq.clear();
        check(ControllerId::baseIdstr(snac) == "303a_83f7", "...but only when there is a Uniq");
        ControllerId::Pad ble;
        ble.vendor = 0x1209; ble.product = 0xFACA; ble.name = "AB";
        check(ControllerId::baseIdstr(ble) == "1209_faca_131", "ControllaBLE: the sum of the name's bytes");
    }

    // 1. No file yet: read reports "not mapped", not an error, and hands back an all-zero
    //    struct rather than garbage.
    ControllerMap::Slots empty;
    check(!ControllerMap::read("045e_02a1", empty, kDir), "read misses when no file exists yet");
    bool allZero = true;
    for (uint32_t v : empty.values) allZero = allZero && (v == 0);
    check(allZero, "an unmapped read hands back an all-zero struct, not garbage");

    // 2. A full round trip: every slot, including the packed OSD slot and the v4 stick clicks, survives write+read
    //    exactly.
    ControllerMap::Slots slots;
    slots.values[ControllerMap::DpadRight] = 0x122; // BTN_DPAD_RIGHT-ish placeholder code
    slots.values[ControllerMap::DpadLeft] = 0x121;
    slots.values[ControllerMap::DpadDown] = 0x120;
    slots.values[ControllerMap::DpadUp] = 0x123;
    slots.values[ControllerMap::A] = 0x130;
    slots.values[ControllerMap::B] = 0x131;
    slots.values[ControllerMap::X] = 0x133;
    slots.values[ControllerMap::Y] = 0x134;
    slots.values[ControllerMap::L] = 0x136;
    slots.values[ControllerMap::R] = 0x137;
    slots.values[ControllerMap::Select] = 0x13a;
    slots.values[ControllerMap::Start] = 0x13b;
    slots.values[ControllerMap::OsdComboPrimary] = 0x13c;
    slots.values[ControllerMap::OsdComboSecondary] = 0x13c;
    ControllerMap::setMenuOk(slots, 0x130);
    ControllerMap::setMenuBack(slots, 0x131);
    slots.values[ControllerMap::Stick1X] = ControllerMap::axisSlotValue(0);  // ABS_X
    slots.values[ControllerMap::Stick1Y] = ControllerMap::axisSlotValue(1);  // ABS_Y
    slots.values[ControllerMap::Stick2X] = ControllerMap::axisSlotValue(3);  // ABS_RX
    slots.values[ControllerMap::Stick2Y] = ControllerMap::axisSlotValue(4);  // ABS_RY
    slots.values[ControllerMap::L3] = 0x13d;   // BTN_THUMBL
    slots.values[ControllerMap::R3] = 0x13e;   // BTN_THUMBR

    check(slots.values[ControllerMap::OsdPacked] == (0x130u | (0x131u << 16)),
          "setMenuOk/setMenuBack pack OK (low 16) and Back (high 16) as documented");

    // setMenuBack must not clobber a low half already set by an earlier setMenuOk call.
    ControllerMap::Slots order;
    ControllerMap::setMenuOk(order, 0x130);
    ControllerMap::setMenuBack(order, 0x131);
    check(order.values[ControllerMap::OsdPacked] == (0x130u | (0x131u << 16)),
          "setMenuOk then setMenuBack composes correctly regardless of call order");

    check(ControllerMap::write("045e_02a1", slots, kDir), "write succeeds");

    struct stat st{};
    check(stat(ControllerMap::pathFor("045e_02a1", kDir).c_str(), &st) == 0 &&
             st.st_size == ControllerMap::kSlotCount * 4,
          "file on disk is exactly 38 * 4 = 152 bytes (no trailer)");

    ControllerMap::Slots roundTripped;
    check(ControllerMap::read("045e_02a1", roundTripped, kDir), "read hits after a write");

    bool identical = true;
    for (int i = 0; i < ControllerMap::kSlotCount; ++i)
        identical = identical && (roundTripped.values[i] == slots.values[i]);
    check(identical, "every one of the 38 slots survives a write+read round trip exactly");
    check(roundTripped.trailerMagic == 0 && roundTripped.misc1 == 0, "a file without a trailer reads back without one");

    // 2b. The trailer (right-stick directions and Misc button) is kept as the Main writes it: 172 or 176 bytes.
    {
        ControllerMap::Slots withTrailer = slots;
        withTrailer.directions[0] = 0x220; withTrailer.directions[1] = 0x221;
        withTrailer.directions[2] = 0x222; withTrailer.directions[3] = 0x223;
        check(ControllerMap::write("trail_a", withTrailer, kDir), "write with directions succeeds");
        struct stat t1{};
        check(stat(ControllerMap::pathFor("trail_a", kDir).c_str(), &t1) == 0 && t1.st_size == 172, "directions only: 172 bytes");
        ControllerMap::Slots back;
        check(ControllerMap::read("trail_a", back, kDir) && back.trailerMagic == ControllerMap::kRightDirectionsMagic &&
                 back.directions[2] == 0x222 && back.misc1 == 0, "directions survive the round trip");
        withTrailer.misc1 = 0x13c;
        check(ControllerMap::write("trail_b", withTrailer, kDir), "write with the Misc button succeeds");
        struct stat t2{};
        check(stat(ControllerMap::pathFor("trail_b", kDir).c_str(), &t2) == 0 && t2.st_size == 176, "with the Misc button: 176 bytes");
        check(ControllerMap::read("trail_b", back, kDir) && back.trailerMagic == ControllerMap::kMisc1Magic && back.misc1 == 0x13c &&
                 back.directions[0] == 0x220, "Misc button and directions survive the round trip");
        // A trailer with a code above KEY_MAX is dropped (the slots are still taken), as the Main does.
        {
            std::ifstream in(ControllerMap::pathFor("trail_b", kDir), std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            bytes[156] = char(0xFF); bytes[157] = char(0xFF);   // directions[0]
            std::ofstream out(ControllerMap::pathFor("trail_c", kDir), std::ios::binary);
            out << bytes;
        }
        ControllerMap::Slots bad;
        check(ControllerMap::read("trail_c", bad, kDir) && bad.trailerMagic == 0 && bad.values[ControllerMap::A] == 0x130,
              "an invalid trailer is ignored, the slots are kept");
    }

    // 2c. Only a v3 file (128 bytes, 32 slots): read as the starting point, slots 32 and up stay empty; a write makes a v4
    //     file next to it and leaves the v3 one alone.
    {
        std::string v3;
        for (int i = 0; i < ControllerMap::kV3SlotCount; ++i) {
            const uint32_t v = (i == ControllerMap::Start) ? 0x13b : 0;
            for (int b = 0; b < 4; ++b) v3 += char((v >> (8 * b)) & 0xFF);
        }
        { std::ofstream f(ControllerMap::legacyPathFor("old_pad", kDir), std::ios::binary); f << v3; }
        ControllerMap::Slots legacy;
        check(ControllerMap::readAny("old_pad", legacy, kDir) == ControllerMap::Source::V3 &&
                 legacy.values[ControllerMap::Start] == 0x13b && legacy.values[ControllerMap::L3] == 0, "a v3 file is read when there is no v4 file");
        legacy.values[ControllerMap::L3] = 0x13d;
        check(ControllerMap::write("old_pad", legacy, kDir), "writing then makes the v4 file");
        ControllerMap::Slots again;
        check(ControllerMap::readAny("old_pad", again, kDir) == ControllerMap::Source::V4 && again.values[ControllerMap::L3] == 0x13d &&
                 again.values[ControllerMap::Start] == 0x13b, "the v4 file wins from then on and kept the v3 buttons");
        struct stat t3{};
        check(stat(ControllerMap::legacyPathFor("old_pad", kDir).c_str(), &t3) == 0, "the v3 file is left in place");
    }

    // 3. A file of the wrong size is treated as unmapped, not decoded as garbage.
    {
        std::ofstream bad(std::string(kDir) + "/input_dead_beef_v4.map", std::ios::binary);
        bad << "not a map file";
    }
    ControllerMap::Slots garbage;
    check(!ControllerMap::read("dead_beef", garbage, kDir),
          "a wrong-sized file is reported as unmapped rather than mis-decoded");

    // 4. A second write overwrites the first cleanly (the read-modify-write contract is the
    //    caller's job — this only has to prove the writer itself does a clean full replace).
    ControllerMap::Slots second;
    second.values[ControllerMap::Start] = 0x999;
    check(ControllerMap::write("045e_02a1", second, kDir), "second write succeeds");
    ControllerMap::Slots afterSecond;
    check(ControllerMap::read("045e_02a1", afterSecond, kDir) &&
             afterSecond.values[ControllerMap::Start] == 0x999 &&
             afterSecond.values[ControllerMap::A] == 0,
          "a second write fully replaces the file rather than merging with the first");

    system(cmd.c_str());

    std::printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
