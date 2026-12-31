#include "bridge/settings/RaGameHash.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>
#include <zlib.h>

namespace RaGameHash {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string extensionOf(const std::string &name) {
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? std::string() : lower(name.substr(dot + 1));
}

uint16_t le16(const std::string &d, size_t at) { return uint16_t(uint8_t(d[at]) | uint8_t(d[at + 1]) << 8); }
uint32_t le32(const std::string &d, size_t at) {
    return uint32_t(uint8_t(d[at])) | uint32_t(uint8_t(d[at + 1])) << 8 | uint32_t(uint8_t(d[at + 2])) << 16 | uint32_t(uint8_t(d[at + 3])) << 24;
}

bool slurp(const std::string &path, std::string &out, size_t limit, std::string &error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "the file cannot be opened"; return false; }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0 || size_t(size) > limit) { error = "the file is too large"; return false; }
    in.seekg(0, std::ios::beg);
    out.resize(size_t(size));
    if (size > 0 && !in.read(&out[0], size)) { error = "the file cannot be read"; return false; }
    return true;
}

// One entry of a zip: the central directory says where it is; stored (0) and deflated (8) entries are read. Only the end of the file (for the
// directory), the directory and the one entry are read, never the whole archive: a ROM set with a 400 MB soundtrack beside the ROM (an MSU-1 patch)
// is a zip of that size, and reading all of it took the GUI's memory (a MiSTer has about 490 MB) and got it killed.
bool readZipEntry(const std::string &zipPath, const std::string &inner, std::string &out, size_t limit, std::string &error) {
    std::ifstream in(zipPath, std::ios::binary);
    if (!in) { error = "the file cannot be opened"; return false; }
    in.seekg(0, std::ios::end);
    const std::streamoff total = in.tellg();
    if (total < 22) { error = "not a zip file"; return false; }
    // The end-of-directory record is in the last 22 + 65535 bytes.
    const size_t tailLen = size_t(std::min<std::streamoff>(total, 22 + 65535));
    std::string tail(tailLen, '\0');
    in.seekg(total - std::streamoff(tailLen), std::ios::beg);
    if (!in.read(&tail[0], std::streamsize(tailLen))) { error = "the file cannot be read"; return false; }
    size_t eocd = std::string::npos;
    for (size_t i = tailLen - 22 + 1; i-- > 0;)
        if (le32(tail, i) == 0x06054b50) { eocd = i; break; }
    if (eocd == std::string::npos) { error = "not a zip file"; return false; }
    const uint16_t count = le16(tail, eocd + 10);
    const uint32_t directorySize = le32(tail, eocd + 12), directoryAt = le32(tail, eocd + 16);
    if (directorySize == 0xFFFFFFFFu || directoryAt == 0xFFFFFFFFu) { error = "a zip64 archive is not supported"; return false; }
    if (directorySize > 16u * 1024u * 1024u || std::streamoff(directoryAt) + std::streamoff(directorySize) > total) { error = "damaged zip file"; return false; }
    std::string zip(directorySize, '\0');   // the central directory only
    in.seekg(std::streamoff(directoryAt), std::ios::beg);
    if (directorySize > 0 && !in.read(&zip[0], std::streamsize(directorySize))) { error = "the file cannot be read"; return false; }

    size_t at = 0;
    for (uint16_t n = 0; n < count && at + 46 <= zip.size(); ++n) {
        if (le32(zip, at) != 0x02014b50) break;
        const uint16_t method = le16(zip, at + 10);
        const uint32_t csize = le32(zip, at + 20), usize = le32(zip, at + 24);
        const uint16_t nameLen = le16(zip, at + 28), extraLen = le16(zip, at + 30), commentLen = le16(zip, at + 32);
        const uint32_t localAt = le32(zip, at + 42);
        if (at + 46 + nameLen > zip.size()) break;
        const std::string name = zip.substr(at + 46, nameLen);
        at += 46 + size_t(nameLen) + extraLen + commentLen;
        if (name != inner) continue;
        if (csize == 0xFFFFFFFFu || usize == 0xFFFFFFFFu || localAt == 0xFFFFFFFFu) { error = "a zip64 entry is not supported"; return false; }
        if (usize > limit || csize > limit) { error = "the ROM is too large"; return false; }
        char local[30];
        in.clear();
        in.seekg(std::streamoff(localAt), std::ios::beg);
        if (std::streamoff(localAt) + 30 > total || !in.read(local, sizeof(local))) { error = "damaged zip entry"; return false; }
        const std::string header(local, sizeof(local));
        if (le32(header, 0) != 0x04034b50) { error = "damaged zip entry"; return false; }
        const std::streamoff data = std::streamoff(localAt) + 30 + le16(header, 26) + le16(header, 28);
        if (data + std::streamoff(csize) > total) { error = "damaged zip entry"; return false; }
        std::string packed(csize, '\0');   // the one entry, as stored in the archive
        in.seekg(data, std::ios::beg);
        if (csize > 0 && !in.read(&packed[0], std::streamsize(csize))) { error = "the file cannot be read"; return false; }
        if (method == 0) { out = std::move(packed); return out.size() == usize; }
        if (method != 8) { error = "an unsupported zip method"; return false; }
        out.assign(usize, '\0');
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) { error = "zip data cannot be read"; return false; }
        z.next_in = reinterpret_cast<Bytef *>(&packed[0]);
        z.avail_in = csize;
        z.next_out = reinterpret_cast<Bytef *>(&out[0]);
        z.avail_out = usize;
        const int rc = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (rc != Z_STREAM_END || z.total_out != usize) { error = "zip data cannot be read"; return false; }
        return true;
    }
    error = "the ROM is not in the zip";
    return false;
}

// ---- PlayStation discs ---------------------------------------------------------------------------------------------------
// rcheevos' rule (src/rhash/hash_disc.c): SYSTEM.CNF of the data track names the boot executable; the hash is the MD5 of that name followed by
// the executable. Only the few sectors needed are read from the image, whatever its size.

// The user data (2048 bytes a sector) of a disc image's first track.
struct DiscImage {
    std::ifstream in;
    uint64_t first = 0;          // the track's first sector in the file
    unsigned size = 0, header = 0;

    bool sector(uint32_t n, uint8_t *out) {
        in.clear();
        in.seekg(std::streamoff((first + n) * size + header), std::ios::beg);
        return bool(in.read(reinterpret_cast<char *>(out), 2048));
    }

    // Raw (2352 or 2336 bytes a sector, a sync pattern in front) or cooked (2048): the volume descriptor in sector 16 tells.
    bool probe() {
        for (unsigned stride : {2352u, 2336u, 2048u}) {
            uint8_t head[32];
            in.clear();
            in.seekg(std::streamoff((first + 16) * stride), std::ios::beg);
            if (!in.read(reinterpret_cast<char *>(head), sizeof(head))) continue;
            static const uint8_t sync[12] = {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0};
            if (stride != 2048 && std::memcmp(head, sync, sizeof(sync)) == 0) header = std::memcmp(head + 25, "CD001", 5) == 0 ? 24 : 16;
            else if (stride == 2048 && std::memcmp(head + 1, "CD001", 5) == 0) header = 0;
            else continue;
            size = stride;
            return true;
        }
        return false;
    }
};

// A .cue: the file of its first track and where that track starts (INDEX 01). Any other file is the image itself.
bool openDisc(const std::string &path, DiscImage &disc, std::string &error) {
    std::string image = path;
    if (extensionOf(path) == "cue") {
        std::ifstream cue(path);
        if (!cue) { error = "the file cannot be opened"; return false; }
        const std::string folder = path.substr(0, path.find_last_of('/') + 1);
        std::string file, line;
        int track = 0;
        while (std::getline(cue, line)) {
            const size_t at = line.find_first_not_of(" \t\xef\xbb\xbf");
            if (at == std::string::npos) continue;
            const std::string rest = line.substr(at), word = lower(rest.substr(0, rest.find_first_of(" \t")));
            if (word == "file") {
                if (track > 0) break;
                const size_t open = rest.find('"'), close = rest.rfind('"');
                if (open != std::string::npos && close > open) file = rest.substr(open + 1, close - open - 1);
                else { std::istringstream words(rest); std::string skip; words >> skip >> file; }
            } else if (word == "track") {
                if (track > 0) break;
                track = 1;
            } else if (word == "index" && track > 0) {
                std::istringstream words(rest);
                std::string skip, time;
                int number = -1;
                words >> skip >> number >> time;
                unsigned m = 0, s = 0, f = 0;
                if (number == 1 && std::sscanf(time.c_str(), "%u:%u:%u", &m, &s, &f) == 3) { disc.first = (m * 60 + s) * 75 + f; break; }
            }
        }
        if (file.empty()) { error = "the cue sheet names no file"; return false; }
        image = folder + file;
    }
    disc.in.open(image, std::ios::binary);
    if (!disc.in) { error = "the disc image cannot be opened"; return false; }
    if (!disc.probe()) { error = "not a data disc image"; return false; }
    return true;
}

// The first sector of a file ("DIR\\NAME" for one in a folder), 0 when the disc has none. Names end in ";<version>" and compare without case.
uint32_t findFile(DiscImage &disc, const std::string &path, uint32_t *bytes = nullptr) {
    uint8_t buffer[2048];
    const auto number = [](const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; };
    if (!disc.sector(16, buffer)) return 0;
    uint32_t at = number(buffer + 156 + 2), length = number(buffer + 156 + 10);   // the root folder, from the volume descriptor
    for (size_t from = 0;;) {
        const size_t slash = path.find('\\', from);
        const std::string name = lower(path.substr(from, slash == std::string::npos ? std::string::npos : slash - from));
        uint32_t found = 0, size = 0;
        const uint32_t sectors = std::min<uint32_t>((length + 2047) / 2048, 64);
        for (uint32_t s = 0; s < sectors && !found; ++s) {
            if (!disc.sector(at + s, buffer)) return 0;
            for (size_t r = 0; r + 34 <= sizeof(buffer) && buffer[r] >= 34 && r + buffer[r] <= sizeof(buffer); r += buffer[r]) {
                const size_t len = buffer[r + 32];
                if (33 + len > buffer[r]) break;
                const std::string entry = lower(std::string(reinterpret_cast<const char *>(buffer + r + 33), len));
                if (entry.substr(0, entry.find(';')) != name) continue;
                found = number(buffer + r + 2);
                size = number(buffer + r + 10);
                break;
            }
        }
        if (!found) return 0;
        if (slash == std::string::npos) {
            if (bytes) *bytes = size;
            return found;
        }
        at = found;
        length = size;
        from = slash + 1;
    }
}

bool hashPlayStation(const std::string &path, std::string &hash, std::string &error) {
    DiscImage disc;
    if (!openDisc(path, disc, error)) return false;
    uint8_t buffer[2048];
    std::string name;
    uint32_t at = 0, size = 0;
    if (const uint32_t cnf = findFile(disc, "SYSTEM.CNF")) {   // "BOOT = cdrom:\SLUS_005.94;1"
        if (disc.sector(cnf, buffer)) {
            std::istringstream lines(std::string(reinterpret_cast<const char *>(buffer), strnlen(reinterpret_cast<const char *>(buffer), 2047)));
            for (std::string line; name.empty() && std::getline(lines, line);) {
                if (line.compare(0, 4, "BOOT") != 0) continue;
                size_t p = 4;
                const auto space = [&]() { while (p < line.size() && std::isspace(static_cast<unsigned char>(line[p]))) ++p; };
                space();
                if (p >= line.size() || line[p] != '=') continue;
                ++p;
                space();
                if (line.compare(p, 6, "cdrom:") == 0) p += 6;
                while (p < line.size() && line[p] == '\\') ++p;
                const size_t start = p;
                while (p < line.size() && line[p] != ';' && !std::isspace(static_cast<unsigned char>(line[p]))) ++p;
                name = line.substr(start, std::min<size_t>(p - start, 63));
            }
        }
    }
    if (!name.empty()) at = findFile(disc, name, &size);
    if (!at) {
        at = findFile(disc, "PSX.EXE", &size);
        name = "PSX.EXE";
    }
    if (!at || !disc.sector(at, buffer)) { error = "the disc has no boot program"; return false; }
    // The program's header says how long it is, without the header's own 2048 bytes.
    if (std::memcmp(buffer, "PS-X EXE", 7) == 0)
        size = (uint32_t(buffer[28]) | uint32_t(buffer[29]) << 8 | uint32_t(buffer[30]) << 16 | uint32_t(buffer[31]) << 24) + 2048;
    if (size > 16u * 1024u * 1024u) { error = "the boot program is too large"; return false; }   // the console has 2 MB of memory
    std::string data = name;
    for (uint32_t done = 0; done < size; done += 2048, ++at) {
        if (!disc.sector(at, buffer)) break;
        data.append(reinterpret_cast<const char *>(buffer), std::min<uint32_t>(2048, size - done));
    }
    hash = md5(data);
    return true;
}

}  // namespace

int consoleFor(const std::string &raCoreName, const std::string &fileName) {
    const std::string ext = extensionOf(fileName);
    if (raCoreName == "SNES") return 3;
    if (raCoreName == "NES") return 7;
    if (raCoreName == "MegaDrive") return ext == "smd" ? 0 : 1;   // interleaved dumps need rcheevos' own de-interleave
    if (raCoreName == "GBA") return 5;
    if (raCoreName == "Gameboy") return ext == "gbc" ? 6 : 4;
    if (raCoreName == "SMS") return ext == "gg" ? 15 : 11;
    if (raCoreName == "PSX") return ext == "cue" || ext == "iso" || ext == "bin" ? 12 : 0;   // chd and exe are not read
    return 0;
}

// ---- MD5 (RFC 1321) ------------------------------------------------------------------------------------------------------

std::string md5(const std::string &data) { return md5(data.data(), data.size()); }

// The message is read in place: whole blocks straight from `data`, then one or two padded blocks of the tail. (It was copied before, which with the
// file and the bytes the hash covers meant three times the ROM in memory.)
std::string md5(const char *data, size_t size) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1,
        0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453,
        0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942,
        0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
        0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d,
        0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
    static const int S[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
                              4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
    uint32_t a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;
    const uint64_t bits = uint64_t(size) * 8;
    const size_t whole = size / 64 * 64;
    std::string tailBlocks(data + whole, size - whole);   // at most 63 bytes, padded to one or two blocks
    tailBlocks += char(0x80);
    while (tailBlocks.size() % 64 != 56) tailBlocks += char(0);
    for (int i = 0; i < 8; ++i) tailBlocks += char((bits >> (8 * i)) & 0xff);
    auto word = [&](size_t off, int i) {
        const unsigned char *q = off < whole ? reinterpret_cast<const unsigned char *>(data) + off + size_t(i) * 4
                                             : reinterpret_cast<const unsigned char *>(tailBlocks.data()) + (off - whole) + size_t(i) * 4;
        return uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24;
    };
    for (size_t off = 0; off < whole + tailBlocks.size(); off += 64) {
        uint32_t M[16];
        for (int i = 0; i < 16; ++i) M[i] = word(off, i);
        uint32_t A = a0, B = b0, C = c0, D = d0;
        for (int i = 0; i < 64; ++i) {
            uint32_t F;
            int g;
            if (i < 16) { F = (B & C) | (~B & D); g = i; }
            else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) % 16; }
            else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) % 16; }
            else { F = C ^ (B | ~D); g = (7 * i) % 16; }
            F = F + A + K[i] + M[g];
            A = D; D = C; C = B;
            B = B + ((F << S[i]) | (F >> (32 - S[i])));
        }
        a0 += A; b0 += B; c0 += C; d0 += D;
    }
    static const char *hex = "0123456789abcdef";
    std::string out;
    for (uint32_t v : {a0, b0, c0, d0})
        for (int i = 0; i < 4; ++i) { const uint8_t b = uint8_t((v >> (8 * i)) & 0xff); out += hex[b >> 4]; out += hex[b & 15]; }
    return out;
}

bool hashedSkip(int console, const std::string &file, size_t &skip, std::string &error) {
    skip = 0;
    if (file.empty()) { error = "the ROM is empty"; return false; }
    switch (console) {
        case 3:   // SNES: a 512-byte copier header is not part of the game
            skip = file.size() % 1024 == 512 ? 512 : 0;
            return true;
        case 7: {   // NES: the 16-byte iNES header, and a 512-byte trainer when the header says so
            if (file.size() >= 16 && file.compare(0, 4, "NES\x1a") == 0) {
                skip = 16;
                if (file[6] & 4) skip += 512;
                if (file.size() <= skip) { error = "the ROM is too short"; return false; }
            }   // else a headerless dump: the whole file
            return true;
        }
        case 1: case 4: case 5: case 6: case 11: case 15:
            return true;
        default:
            error = "this system is not supported";
            return false;
    }
}

bool hashedBytes(int console, const std::string &file, std::string &out, std::string &error) {
    size_t skip = 0;
    if (!hashedSkip(console, file, skip, error)) return false;
    out = file.substr(skip);
    return true;
}

bool readRom(const std::string &path, std::string &out, std::string &error, size_t limit) {
    const size_t zipAt = lower(path).find(".zip/");
    if (zipAt != std::string::npos) return readZipEntry(path.substr(0, zipAt + 4), path.substr(zipAt + 5), out, limit, error);
    return slurp(path, out, limit, error);
}

bool hashRom(int console, const std::string &path, std::string &hash, std::string &error) {
    if (console == 12) return hashPlayStation(path, hash, error);
    std::string file;
    if (!readRom(path, file, error)) return false;
    size_t skip = 0;
    if (!hashedSkip(console, file, skip, error)) return false;
    hash = md5(file.data() + skip, file.size() - skip);   // the bytes the hash covers are a range of the file: no second copy
    return true;
}

}  // namespace RaGameHash
