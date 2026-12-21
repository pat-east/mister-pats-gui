#include "ControllerMap.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#include "SafeFileWrite.h"

namespace {

// Explicit little-endian pack/unpack rather than a raw struct memcpy — this file's byte
// layout is a fact about MiSTer's own ARM binary, not about whatever machine happens to be
// compiling or running this code (this project's own test suite runs on the host machine,
// not the MiSTer's ARM Linux).
void putLE32(std::string &out, uint32_t value) {
    out += char(value & 0xFF);
    out += char((value >> 8) & 0xFF);
    out += char((value >> 16) & 0xFF);
    out += char((value >> 24) & 0xFF);
}

uint32_t getLE32(const unsigned char *bytes) {
    return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16) |
          (uint32_t(bytes[3]) << 24);
}

bool slurp(const std::string &path, std::string &content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    content = buffer.str();
    return true;
}

constexpr size_t kV4Size = ControllerMap::kSlotCount * 4;                       // 152
constexpr size_t kV3Size = ControllerMap::kV3SlotCount * 4;                     // 128
constexpr size_t kDirectionsSize = kV4Size + 4 + 4 * 4;                         // 172: trailer without the misc button
constexpr size_t kMisc1Size = kDirectionsSize + 4;                              // 176

// Main's rules (input.cpp, loading a saved map): the slots are always taken; the trailer only when the file has exactly the
// size that belongs to its marker and every code is a key code.
void readTrailer(const unsigned char *bytes, size_t size, ControllerMap::Slots &out) {
    const bool directionsOnly = size == kDirectionsSize;
    const bool withMisc = size == kMisc1Size;
    if (!directionsOnly && !withMisc) return;
    const uint32_t magic = getLE32(bytes + kV4Size);
    if (directionsOnly && magic != ControllerMap::kRightDirectionsMagic) return;
    if (withMisc && magic != ControllerMap::kMisc1Magic) return;
    uint32_t directions[4];
    for (int i = 0; i < 4; ++i) {
        directions[i] = getLE32(bytes + kV4Size + 4 + size_t(i) * 4);
        if (directions[i] > ControllerMap::kMaxKeyCode) return;
    }
    uint32_t misc1 = 0;
    if (withMisc) {
        misc1 = getLE32(bytes + kDirectionsSize);
        if (misc1 > ControllerMap::kMaxKeyCode) return;
    }
    out.trailerMagic = magic;
    for (int i = 0; i < 4; ++i) out.directions[i] = directions[i];
    out.misc1 = misc1;
}

} // namespace

namespace ControllerMap {

std::string pathFor(const std::string &idstr, const std::string &inputsDir) {
    return inputsDir + "/input_" + idstr + "_v4.map";
}

std::string legacyPathFor(const std::string &idstr, const std::string &inputsDir) {
    return inputsDir + "/input_" + idstr + "_v3.map";
}

Source readAny(const std::string &idstr, Slots &out, const std::string &inputsDir) {
    out = Slots{};

    std::string content;
    // A file shorter than a v4 file is not this format — treated the same as "no mapping yet" rather than trusting a
    // partial read, since a wizard building on top of garbage would silently produce a worse-than-empty mapping.
    if (slurp(pathFor(idstr, inputsDir), content) && content.size() >= kV4Size) {
        const unsigned char *bytes = reinterpret_cast<const unsigned char *>(content.data());
        for (int i = 0; i < kSlotCount; ++i) out.values[i] = getLE32(bytes + i * 4);
        readTrailer(bytes, content.size(), out);
        return Source::V4;
    }

    if (slurp(legacyPathFor(idstr, inputsDir), content) && content.size() == kV3Size) {
        const unsigned char *bytes = reinterpret_cast<const unsigned char *>(content.data());
        for (int i = 0; i < kV3SlotCount; ++i) out.values[i] = getLE32(bytes + i * 4);
        return Source::V3;
    }

    out = Slots{};
    return Source::None;
}

bool read(const std::string &idstr, Slots &out, const std::string &inputsDir) {
    return readAny(idstr, out, inputsDir) != Source::None;
}

bool write(const std::string &idstr, const Slots &slots, const std::string &inputsDir) {
    std::string content;
    content.reserve(kMisc1Size);
    for (int i = 0; i < kSlotCount; ++i) putLE32(content, slots.values[i]);

    // The trailer exactly as the Main writes it: only when there is something in it.
    const bool anyDirection = slots.directions[0] || slots.directions[1] || slots.directions[2] || slots.directions[3];
    if (slots.misc1 || anyDirection) {
        putLE32(content, slots.misc1 ? kMisc1Magic : kRightDirectionsMagic);
        for (int i = 0; i < 4; ++i) putLE32(content, slots.directions[i]);
        if (slots.misc1) putLE32(content, slots.misc1);
    }

    return SafeFileWrite::atomicWrite(pathFor(idstr, inputsDir), content);
}

} // namespace ControllerMap
