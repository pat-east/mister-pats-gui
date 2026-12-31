#pragma once

// What a ROM is, wherever it is and whatever it is called (docs/CURATION.md, 3.2). Nothing of its name or folder goes in, so a game keeps
// its identity when it is renamed, moved or packed.
//   "<size>-<crc32>"         the whole content: files up to kLargestFile and everything in a zip, loose or packed the same
//   "h<bytes>-<sha1>"        a CHD: the size and checksum of the disc its header names
//   "p<size>-<crc32>"        a larger file (disc images, MSU-1 ROMs, big .neo): CRC32 over kSamples blocks spread over it
//   "a<length>-<crc32>"      an .mra: its core and set name
// Only the first two say that two files are the same (exact()).

#include "GameNames.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace romid {

constexpr long long kLargestFile = 4LL * 1024 * 1024;   // a larger loose file is sampled, not read through: a library has to be taken in within minutes
constexpr int kSamples = 4;
constexpr long long kSampleBlock = 64 * 1024;

// Whether the same id means the same content. Of a sampled file or an .mra it only says "probably": such files are never listed once
// or taken for one another without asking.
inline bool exact(const std::string &id) { return !id.empty() && ((id[0] >= '0' && id[0] <= '9') || id[0] == 'h'); }

// Whether the file at `path` is a mere copy of every other file with this id. An MSU-1 pack never is: two of them can hold the same ROM
// and different music, which the id of the ROM does not see.
inline bool interchangeable(const std::string &id, const std::string &path) { return exact(id) && !gamenames::isMsuName(path); }

// The id of the ROM at `path`: a loose file, "<zip>.zip/<inner path>", a zip with one ROM (with several that stay one game, the smallest
// id of them), or a disc game's folder (its first disc). A zip's central directory says size and CRC32, so nothing is unpacked. Empty:
// nothing to read there. `extensions`: the system's, to tell the ROM in a zip from what lies beside it.
std::string of(const std::string &path, const std::vector<std::string> &extensions);

// The ids taken so far, so that a file is read once: by path, with the size and time it had. Kept in the cache database (db/Cache.h),
// without it the files are read again. Not for use from two threads at a time.
class Cache {
public:
    Cache();
    // The same as of(), reading only what is new or has changed.
    std::string of(const std::string &path, const std::vector<std::string> &extensions);
    void forget(const std::string &path) { entries_.erase(path); }   // the next of() reads it, whatever its size and time say
    bool save();   // keeps what was read since the last time
    // Looks for collisions among the ids taken and writes what it finds to the log: how often the sampled method would have given two
    // different files the same id (tried on every file that was read through), and the sampled files that share one.
    void report() const;

private:
    struct Entry { std::string stamp, id, sample; };   // sample: what sampling would give, for a file that was read through
    std::map<std::string, Entry> entries_;
    std::set<std::string> asked_;   // the paths of this run: report() says nothing about files that may be gone
    std::set<std::string> changed_;
};

}  // namespace romid
