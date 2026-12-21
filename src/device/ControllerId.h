#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// MiSTer's own controller identity, in the forms different parts of it use. See
// docs/CONTROLLER.md ("Identifying a controller" and "controller_unique_mapping in detail") for why this has to be the
// evdev-reported vendor/product, not whatever lsusb prints for the same physical hardware, and for how the unique
// mapping id is built. Everything here reproduces Main_MiSTer (input.cpp mergedevs(), the idstr code in the device scan,
// joymapping.cpp get_unique_mapping()) so the GUI names the same `.map` file the Main reads.
namespace ControllerId {

// The 8-hex-digit form `deadzone=` uses: vendor and product packed into one uint32,
// e.g. vendor 0x045e, product 0x02a1 -> 0x045e02a1.
inline uint32_t vidPid(uint16_t vendor, uint16_t product) {
    return (uint32_t(vendor) << 16) | uint32_t(product);
}

// The plain `<vid>_<pid>` form — lower-case, zero-padded to 4 hex digits each, joined with an underscore.
inline std::string idstr(uint16_t vendor, uint16_t product) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%04x_%04x", vendor, product);
    return buffer;
}

// What the kernel tells about one input node (`/proc/bus/input/devices`, the same fields EVIOCGPHYS / EVIOCGUNIQ read).
struct Pad {
    uint16_t vendor = 0;
    uint16_t product = 0;
    std::string name;
    std::string phys;   // "usb-ffb40000.usb-1.6/input0"; empty for some devices
    std::string uniq;   // a serial or, for Bluetooth, the MAC; empty for most USB pads
};

// Main's str_hash(): djb2, start value 5381, over unsigned 32-bit arithmetic.
inline uint32_t strHash(const std::string &text, uint32_t initial = 5381) {
    uint32_t hash = initial;
    for (unsigned char c : text) hash = ((hash << 5) + hash) + c;
    return hash;
}

// The device id Main builds from the two kernel lines: "Phys/Uniq" when both exist, else whichever exists.
inline std::string deviceId(const std::string &phys, const std::string &uniq) {
    if (!phys.empty() && !uniq.empty()) return phys + "/" + uniq;
    if (!phys.empty()) return phys;
    return uniq;
}

// Main's `unique_hash`: the hash of the device id, continued over the Uniq text. It does not contain the `/N` suffix
// make_unique() adds afterwards. Zero when there is neither Phys nor Uniq (Main never sets one then).
inline uint32_t uniqueHash(const std::string &phys, const std::string &uniq) {
    const std::string id = deviceId(phys, uniq);
    if (id.empty()) return 0;
    return strHash(uniq, strHash(id));
}

// Main's own name for the controller before any unique suffix. Most pads are `<vid>_<pid>`. A few adapters that tell
// their modes or units apart by Uniq (Arduino and Teensy boards, Reflex Adapt, RetroZord, USB SuperSNAC) add the Uniq text,
// ControllaBLE adds a sum of its name's bytes.
inline std::string baseIdstr(const Pad &pad) {
    const uint16_t v = pad.vendor, p = pad.product;
    const bool byUniq = (v == 0x2341 || (v == 0x16C0 && (p >> 8) == 0x4) || (v == 0x16D0 && (p == 0x127E || p == 0x1460)) ||
                         (v == 0x1209 && p == 0x595A) || (v == 0x303A && p == 0x83F7)) && !pad.uniq.empty();
    if (byUniq) {
        std::string text = idstr(v, p) + "_" + pad.uniq;
        for (char &c : text)
            if (c == '/' || c == ' ' || c == '*' || c == ':') c = '_';
        return text;
    }
    if (v == 0x1209 && (p == 0xFACE || p == 0xFACA)) {
        int sum = 0;
        for (unsigned char c : pad.name) sum += c;
        return idstr(v, p) + "_" + std::to_string(sum);
    }
    return idstr(v, p);
}

// The `controller_unique_mapping` entries of MiSTer.ini, one number per line, in file order (Main collects every line into an
// array). An entry of 1 means every controller, any other value is a `0xVVVVPPPP` pair; the first 0 ends the list.
using UniqueSetting = std::vector<uint32_t>;

// Parses one ini value the way Main does (strtoul, base 0). Empty text gives no entry.
inline void addUniqueEntry(UniqueSetting &setting, const std::string &text) {
    if (text.empty()) return;
    setting.push_back(uint32_t(std::strtoul(text.c_str(), nullptr, 0)));
}

// True when this pad's mapping carries the unique hash (joymapping.cpp get_unique_mapping()).
inline bool isUnique(uint16_t vendor, uint16_t product, const UniqueSetting &setting) {
    for (uint32_t entry : setting) {
        if (!entry) break;
        if (entry == 1 || entry == vidPid(vendor, product)) return true;
    }
    return false;
}

// The name part of the `.map` file for this pad: `<base>` or, when unique mapping applies to it, `<base>_<hash>` (8 hex digits).
inline std::string idstr(const Pad &pad, const UniqueSetting &setting) {
    std::string base = baseIdstr(pad);
    if (!isUnique(pad.vendor, pad.product, setting)) return base;
    char hash[16];
    std::snprintf(hash, sizeof(hash), "_%08x", uniqueHash(pad.phys, pad.uniq));
    return base + hash;
}

} // namespace ControllerId
