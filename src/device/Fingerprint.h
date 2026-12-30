#pragma once

// What a file is recognized by after it was moved or renamed (docs/CURATION.md, 3.8).

#include <string>

namespace fingerprint {

constexpr long long kWholeCrcLimit = 64LL * 1024 * 1024;   // no "crc32" of a larger file

// "fp1": size and CRC32 over up to eight 32 KiB blocks spread over the file. "crc32": the whole file, up to kWholeCrcLimit.
// "arc1": rbf and setname of an .mra. Empty when the file cannot be read, or the algorithm does not apply to it.
std::string of(const std::string &algorithm, const std::string &path);

}  // namespace fingerprint
