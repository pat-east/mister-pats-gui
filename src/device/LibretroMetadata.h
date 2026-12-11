#pragma once

#include <atomic>
#include <map>
#include <string>
#include <vector>

#include "Paths.h"

class Downloader;

// What the game list can show about a game that the file name does not say: developer, publisher, genre, release year and
// the number of players. Empty means unknown; nothing is invented.
struct GameMeta {
    std::string developer, publisher, genre, year, players;
    bool empty() const { return developer.empty() && publisher.empty() && genre.empty() && year.empty() && players.empty(); }
};

// Game facts from the libretro-database project (libretro/libretro-database, folder metadat/): one plain text file per field
// and system, no account and no key. Fetched only when the user asks (Settings -> Game data -> Game info), merged into one small
// file per system on the card, and read from there. A game is found by its normalised title, the rule LibretroIndex uses for
// covers, never by a ROM checksum (that would mean reading every ROM from the drive).
//
// Licence of the data: CC BY-SA 4.0, named in NOTICE and the README.
class LibretroMetadata {
public:
    // The fields fetched, in the order of the columns of a cache file.
    static const std::vector<std::string> &fields();   // {"developer","publisher","genre","releaseyear","maxusers"}

    // Where a field of a platform is downloaded from.
    static std::string datUrl(const std::string &field, const std::string &platform);

    // The cache file of a system inside `directory`.
    static std::string cacheFile(const std::string &directory, const std::string &systemKey);

    // Reads one downloaded field file: for every game block the title ("comment") and the value of `key`
    // ("developer", "releaseyear", "users" ...). First value of a title key wins. Returns the number of titles read.
    static size_t parseDat(const std::string &path, const std::string &key,
                           std::map<std::string, std::string> &valueByTitle);

    // Merges the five field maps (title key -> value, in the order of fields()) and writes the cache file atomically.
    // Returns false when it could not be written. A system with no value at all writes no file and returns false.
    static bool writeCache(const std::string &file, const std::vector<std::map<std::string, std::string>> &byField);

    // One system's download, one field per step() so the caller can pace it (a download takes about a second).
    // begin(), then step() until it returns false; wrote() says whether a cache file came out of it.
    struct Job {
        std::string systemKey, platform, file;
        std::vector<std::map<std::string, std::string>> byField;
        size_t next = 0;            // the field the next step fetches
        size_t fetched = 0;         // fields that arrived
        std::string error;
        bool done() const { return next >= fields().size(); }
    };
    static Job begin(const std::string &systemKey, const std::string &platform, const std::string &directory);
    // One download and parse. When the last field is in, the cache is written. Returns true while more steps remain.
    static bool step(Job &job, Downloader &downloader, const std::string &scratchFile);
    // True when the finished job produced a cache file.
    static bool wrote(const Job &job) { return job.done() && job.fetched > 0 && job.error.empty(); }

    // ---- reading
    // Loads a cache file. False when it does not exist or is empty.
    bool load(const std::string &file);
    // The facts of a title (any name: bracketed parts are dropped, only letters and digits count).
    bool lookup(const std::string &title, GameMeta &out) const;
    size_t size() const { return byTitle_.size(); }

    // The same rule LibretroIndex::normalise has, kept here so the test of this class stands alone.
    static std::string key(const std::string &title);

    // Where the cache files live: a folder of its own on the card (never inside gamesdb/, which is replaced as a whole).
    static constexpr const char *kDirectory = MISTER_PAT_ROOT "/game-info";

    static constexpr const char *kHost = "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat";

private:
    std::map<std::string, GameMeta> byTitle_;
};
