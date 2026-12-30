#include "Fingerprint.h"

#include <cstdio>
#include <strings.h>
#include <sys/stat.h>
#include <vector>
#include <zlib.h>

namespace fingerprint {
namespace {

constexpr size_t kBlock = 32 * 1024;
constexpr int kBlocks = 8;

std::string hex(uLong value) {
    char text[9];
    std::snprintf(text, sizeof text, "%08lx", static_cast<unsigned long>(value));
    return text;
}

// The text between <tag> and </tag>.
std::string element(const std::string &text, const std::string &tag) {
    const size_t open = text.find("<" + tag + ">");
    if (open == std::string::npos) return {};
    const size_t from = open + tag.size() + 2, to = text.find("</" + tag + ">", from);
    return to == std::string::npos ? std::string() : text.substr(from, to - from);
}

}  // namespace

std::string of(const std::string &algorithm, const std::string &path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return {};
    const long long size = st.st_size;
    const bool mra = path.size() > 4 && strcasecmp(path.c_str() + path.size() - 4, ".mra") == 0;
    if (algorithm == "arc1" && (!mra || size > 1024 * 1024)) return {};
    if (algorithm == "crc32" && size > kWholeCrcLimit) return {};
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return {};
    std::string out;
    if (algorithm == "arc1") {
        std::string text(size_t(size), '\0');
        text.resize(std::fread(&text[0], 1, text.size(), file));
        const std::string rbf = element(text, "rbf"), set = element(text, "setname");
        if (!rbf.empty() && !set.empty()) out = rbf + "|" + set;
    } else {
        std::vector<unsigned char> block(kBlock);
        uLong crc = crc32(0, nullptr, 0);
        const bool whole = algorithm == "crc32" || size <= static_cast<long long>(kBlock) * kBlocks;
        bool ok = true;
        if (whole) {
            for (size_t read; (read = std::fread(block.data(), 1, block.size(), file)) > 0;) crc = crc32(crc, block.data(), uInt(read));
        } else {
            for (int i = 0; ok && i < kBlocks; ++i) {
                ok = fseeko(file, off_t((size - static_cast<long long>(kBlock)) * i / (kBlocks - 1)), SEEK_SET) == 0 &&
                     std::fread(block.data(), 1, block.size(), file) == block.size();
                if (ok) crc = crc32(crc, block.data(), uInt(block.size()));
            }
        }
        if (ok && !std::ferror(file)) out = algorithm == "fp1" ? std::to_string(size) + "-" + hex(crc) : hex(crc);
    }
    std::fclose(file);
    return out;
}

}  // namespace fingerprint
