#include "bridge/settings/RaGameHash.h"

#include <algorithm>
#include <cstdint>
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

// One entry of a zip: the central directory says where it is; stored (0) and deflated (8) entries are read.
bool readZipEntry(const std::string &zipPath, const std::string &inner, std::string &out, size_t limit, std::string &error) {
    std::string zip;
    if (!slurp(zipPath, zip, 512u * 1024u * 1024u, error)) return false;
    if (zip.size() < 22) { error = "not a zip file"; return false; }
    size_t eocd = std::string::npos;
    for (size_t i = zip.size() - 22 + 1; i-- > 0 && zip.size() - i <= 22 + 65535;)
        if (le32(zip, i) == 0x06054b50) { eocd = i; break; }
    if (eocd == std::string::npos) { error = "not a zip file"; return false; }
    const uint16_t count = le16(zip, eocd + 10);
    size_t at = le32(zip, eocd + 16);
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
        if (usize > limit) { error = "the ROM is too large"; return false; }
        if (size_t(localAt) + 30 > zip.size() || le32(zip, localAt) != 0x04034b50) { error = "damaged zip entry"; return false; }
        const size_t data = size_t(localAt) + 30 + le16(zip, localAt + 26) + le16(zip, localAt + 28);
        if (data + csize > zip.size()) { error = "damaged zip entry"; return false; }
        if (method == 0) { out.assign(zip, data, csize); return out.size() == usize; }
        if (method != 8) { error = "an unsupported zip method"; return false; }
        out.assign(usize, '\0');
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) { error = "zip data cannot be read"; return false; }
        z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(zip.data() + data));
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

}  // namespace

int consoleFor(const std::string &raCoreName, const std::string &fileName) {
    const std::string ext = extensionOf(fileName);
    if (raCoreName == "SNES") return 3;
    if (raCoreName == "NES") return 7;
    if (raCoreName == "MegaDrive") return ext == "smd" ? 0 : 1;   // interleaved dumps need rcheevos' own de-interleave
    if (raCoreName == "GBA") return 5;
    if (raCoreName == "Gameboy") return ext == "gbc" ? 6 : 4;
    if (raCoreName == "SMS") return ext == "gg" ? 15 : 11;
    return 0;
}

// ---- MD5 (RFC 1321) ------------------------------------------------------------------------------------------------------

std::string md5(const std::string &data) {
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
    std::string msg = data;
    const uint64_t bits = uint64_t(data.size()) * 8;
    msg += char(0x80);
    while (msg.size() % 64 != 56) msg += char(0);
    for (int i = 0; i < 8; ++i) msg += char((bits >> (8 * i)) & 0xff);
    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t M[16];
        for (int i = 0; i < 16; ++i) M[i] = le32(msg, off + size_t(i) * 4);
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

bool hashedBytes(int console, const std::string &file, std::string &out, std::string &error) {
    if (file.empty()) { error = "the ROM is empty"; return false; }
    switch (console) {
        case 3:   // SNES: a 512-byte copier header is not part of the game
            out = file.size() % 1024 == 512 ? file.substr(512) : file;
            return true;
        case 7: {   // NES: the 16-byte iNES header, and a 512-byte trainer when the header says so
            if (file.size() >= 16 && file.compare(0, 4, "NES\x1a") == 0) {
                size_t skip = 16;
                if (file[6] & 4) skip += 512;
                if (file.size() <= skip) { error = "the ROM is too short"; return false; }
                out = file.substr(skip);
            } else {
                out = file;   // a headerless dump
            }
            return true;
        }
        case 1: case 4: case 5: case 6: case 11: case 15:
            out = file;
            return true;
        default:
            error = "this system is not supported";
            return false;
    }
}

bool readRom(const std::string &path, std::string &out, std::string &error, size_t limit) {
    const size_t zipAt = lower(path).find(".zip/");
    if (zipAt != std::string::npos) return readZipEntry(path.substr(0, zipAt + 4), path.substr(zipAt + 5), out, limit, error);
    return slurp(path, out, limit, error);
}

bool hashRom(int console, const std::string &path, std::string &hash, std::string &error) {
    std::string file, covered;
    if (!readRom(path, file, error) || !hashedBytes(console, file, covered, error)) return false;
    hash = md5(covered);
    return true;
}

}  // namespace RaGameHash
