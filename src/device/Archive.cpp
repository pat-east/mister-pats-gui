#include "Archive.h"

#include <algorithm>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

constexpr long kMaxTail = 65558 + 20;  // the end record, the largest possible comment and the zip64 locator in front
constexpr uint64_t kMaxDirectory = 64 * 1024 * 1024;

uint16_t read16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }

uint32_t read32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

uint64_t read64(const uint8_t *p) { return uint64_t(read32(p)) | (uint64_t(read32(p + 4)) << 32); }

// The unpacked size of an entry too large for its header: the first value of its zip64 extra field.
uint64_t zip64Size(const uint8_t *extra, size_t length, uint64_t otherwise) {
    for (size_t at = 0; at + 4 <= length; at += 4u + read16(extra + at + 2))
        if (read16(extra + at) == 1 && read16(extra + at + 2) >= 8 && at + 12 <= length) return read64(extra + at + 4);
    return otherwise;
}

} // namespace

std::vector<ArchiveEntry> Archive::list(const std::string &path) {
    std::vector<ArchiveEntry> out;

    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return out;

    // 64 bit positions throughout: a zip can be larger than 2 GB, which "long" cannot say on the MiSTer.
    const long long size = fseeko(file, 0, SEEK_END) == 0 ? static_cast<long long>(ftello(file)) : -1;
    if (size < 22) { std::fclose(file); return out; }

    const long tailLength = (size < kMaxTail) ? long(size) : kMaxTail;
    std::vector<uint8_t> tail;
    tail.resize(size_t(tailLength));

    if (fseeko(file, off_t(size - tailLength), SEEK_SET) != 0 || std::fread(tail.data(), 1, size_t(tailLength), file) != size_t(tailLength)) {
        std::fclose(file);
        return out;
    }

    long endRecord = -1;
    for (long i = tailLength - 22; i >= 0; --i) {
        if (std::memcmp(&tail[size_t(i)], "PK\x05\x06", 4) == 0) { endRecord = i; break; }
    }
    if (endRecord < 0) { std::fclose(file); return out; }

    uint64_t count = read16(&tail[size_t(endRecord) + 10]);
    uint64_t directorySize = read32(&tail[size_t(endRecord) + 12]);
    uint64_t directoryOffset = read32(&tail[size_t(endRecord) + 16]);

    // Past 4 GB or 65535 files the values here are all ones, and a locator in front names the zip64 record that has the real ones.
    if ((count == 0xffff || directorySize == 0xffffffffu || directoryOffset == 0xffffffffu) && endRecord >= 20 &&
        std::memcmp(&tail[size_t(endRecord) - 20], "PK\x06\x07", 4) == 0) {
        const uint64_t at = read64(&tail[size_t(endRecord) - 20 + 8]);
        uint8_t record[56];
        if (at < uint64_t(size) && fseeko(file, off_t(at), SEEK_SET) == 0 && std::fread(record, 1, sizeof record, file) == sizeof record &&
            std::memcmp(record, "PK\x06\x06", 4) == 0) {
            count = read64(record + 32);
            directorySize = read64(record + 40);
            directoryOffset = read64(record + 48);
        }
    }

    if (!count || !directorySize || directorySize > kMaxDirectory || directoryOffset >= uint64_t(size)) {
        std::fclose(file);
        return out;
    }

    std::vector<uint8_t> directory;
    directory.resize(size_t(directorySize));
    const bool sought = fseeko(file, off_t(directoryOffset), SEEK_SET) == 0;
    const size_t got = sought ? std::fread(directory.data(), 1, directory.size(), file) : 0;
    std::fclose(file);
    if (got != directory.size()) return out;

    size_t pos = 0;
    for (uint64_t i = 0; i < count && pos + 46 <= directory.size(); ++i) {
        if (std::memcmp(&directory[pos], "PK\x01\x02", 4) != 0) break;

        const uint32_t crc32 = read32(&directory[pos + 16]);
        const uint16_t nameLength = read16(&directory[pos + 28]);
        const uint16_t extraLength = read16(&directory[pos + 30]);
        const uint16_t commentLength = read16(&directory[pos + 32]);
        if (pos + 46 + nameLength > directory.size()) break;

        std::string name(reinterpret_cast<const char *>(&directory[pos + 46]), nameLength);
        uint64_t unpacked = read32(&directory[pos + 24]);
        if (unpacked == 0xffffffffu && pos + 46u + nameLength + extraLength <= directory.size())
            unpacked = zip64Size(&directory[pos + 46 + nameLength], extraLength, unpacked);
        if (!name.empty() && name.back() != '/') out.push_back({std::move(name), crc32, unpacked});

        pos += 46u + nameLength + extraLength + commentLength;
    }

    return out;
}

std::vector<std::string> Archive::entries(const std::string &path) {
    std::vector<std::string> out;
    for (ArchiveEntry &entry : list(path)) out.push_back(std::move(entry.name));
    return out;
}

namespace {

bool macLeftover(const std::string &name) {
    const size_t slash = name.find_last_of('/');
    return name.compare(0, 9, "__MACOSX/") == 0 || name.compare(slash == std::string::npos ? 0 : slash + 1, 2, "._") == 0;
}

bool isRom(const std::string &name, const std::vector<std::string> &extensions) {
    if (macLeftover(name)) return false;
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    const char *ext = name.c_str() + dot + 1;
    if (strcasecmp(ext, "zip") == 0) return false;
    for (const std::string &wanted : extensions)
        if (strcasecmp(ext, wanted.c_str() + (!wanted.empty() && wanted[0] == '.' ? 1 : 0)) == 0) return true;
    return false;
}

}  // namespace

std::vector<ArchiveEntry> Archive::roms(const std::string &path, const std::vector<std::string> &extensions) {
    std::vector<ArchiveEntry> out;
    for (ArchiveEntry &entry : list(path))
        if (isRom(entry.name, extensions)) out.push_back(std::move(entry));
    std::sort(out.begin(), out.end(), [](const ArchiveEntry &a, const ArchiveEntry &b) { return a.name < b.name; });
    return out;
}

bool Archive::splitMember(const std::string &path, std::string &archive, std::string &member) {
    for (size_t at = 0; at + 5 <= path.size(); ++at)
        if (strncasecmp(path.c_str() + at, ".zip/", 5) == 0) {
            archive = path.substr(0, at + 4);
            member = path.substr(at + 5);
            return !member.empty();
        }
    return false;
}

std::string Archive::findRom(const std::string &path, const std::vector<std::string> &extensions) {
    for (const std::string &name : entries(path))
        if (isRom(name, extensions)) return name;
    return std::string();
}
