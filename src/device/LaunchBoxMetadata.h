#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "GameMeta.h"
#include "Paths.h"

// Game facts and the community rating from the LaunchBox Games Database (gamesdb.launchbox-app.com). The operator publishes one
// archive, Metadata.zip (about 110 MB, 530 MB unpacked), with every game of every platform. It has no licence of its own and its
// use by other tools is tolerated, so this project never hosts or redistributes it: the device fetches the archive itself, only
// when the user asks (Settings -> Game data -> Game info), reads it in one pass and keeps a few MB of facts on the card, one small
// file per system. Descriptions, images and links in the archive are not kept.
//
// A game is found by its normalised title (letters and digits of the words outside brackets, articles left out) or by one of the
// database's alternate names.
class LaunchBoxMetadata {
public:
    static constexpr const char *kDirectory = MISTER_PAT_ROOT "/game-info-launchbox";
    static constexpr const char *kUrl = "https://gamesdb.launchbox-app.com/Metadata.zip";
    // Roughly what the archive weighs; only used to draw the download bar.
    static constexpr uint64_t kExpectedBytes = 112ull * 1000 * 1000;

    // The database's platform for a system of the game list ("SNES" -> "Super Nintendo Entertainment System"); empty = none.
    static std::string platformFor(const std::string &systemKey);

    static std::string cacheFile(const std::string &directory, const std::string &systemKey);
    // The other names of the games (regional titles, "Rockman" for "Mega Man"), one game per line, for finding box art under a different name.
    static std::string namesFile(const std::string &directory, const std::string &systemKey);

    // The names the database knows a game by. Read by the box art scraper: a ROM title libretro does not know may be a game it has under another name.
    class Names {
    public:
        bool load(const std::string &file);
        // The other names of the game that `title` is one name of; empty when the game is unknown or two games share the title.
        std::vector<std::string> alternatesOf(const std::string &title) const;
        // The title LaunchBox itself gives the game; empty when unknown, in doubt, or the game has no other name.
        std::string titleOf(const std::string &title) const;
        size_t size() const { return groups_.size(); }
    private:
        std::vector<std::vector<std::string>> groups_;
        std::unordered_map<std::string, std::vector<size_t>> byKey_;
    };

    // The key a title is stored and found by.
    static std::string key(const std::string &title);

    // ---- reading the cache files
    bool load(const std::string &file);
    bool lookup(const std::string &title, GameMeta &out) const;
    size_t size() const { return byTitle_.size(); }

    // ---- importing the archive, a block of the unpacked XML per step so the caller can pace it
    // One pass over Metadata.xml inside the zip: memory stays at one 64 KiB window plus one <Game> element. The archive is a file
    // on the card (the download); nothing is written until finish().
    class Import {
    public:
        ~Import() { close(); }

        // `wanted`: database platform -> keys of the systems that use it. False (error() says why) when the archive cannot be read.
        bool begin(const std::string &zipFile, const std::map<std::string, std::vector<std::string>> &wanted);

        // Reads about 256 KiB of the XML. True while more follows; false when the end is reached or it failed.
        bool step();
        bool failed() const { return !error_.empty(); }
        const std::string &error() const { return error_; }
        float progress() const;   // 0..1, the position inside the archive

        // Writes one file per system with games (a file with unchanged content is left alone: the card is spared). Returns false when
        // nothing was found for any system or a write failed (error() says which).
        bool finish(const std::string &directory);

        size_t gamesSeen() const { return seen_; }
        size_t systems() const { return systemsWithGames_; }     // systems that have a file now
        size_t rewritten() const { return rewritten_; }          // files that changed
        size_t games() const { return kept_; }                   // games kept, over all systems
        size_t rated() const { return rated_; }                  // of them with a rating

    private:
        struct Row {
            std::string developer, publisher, genre, year, players, rating, votes;
            long voteCount = 0;
        };
        struct Kept { Row row; std::string platform; std::vector<std::string> names; };   // names: the title, then the alternate names

        void close();
        void feed(const char *data, size_t n);
        void element(const std::string &block, bool isGame);
        void add(const std::string &platform, const std::string &title, const Row &row);

        std::map<std::string, std::vector<std::string>> wanted_;
        std::map<std::string, std::map<std::string, Row>> bySystem_;   // system key -> title key -> row
        std::unordered_map<std::string, Kept> byId_;                   // database id -> the game, for its alternate names
        std::string pend_, error_;
        FILE *file_ = nullptr;
        void *zs_ = nullptr;                                           // z_stream, kept out of this header
        std::vector<unsigned char> in_;
        uint64_t compressedLeft_ = 0, compressedTotal_ = 0;
        bool ended_ = false;
        size_t seen_ = 0, kept_ = 0, rated_ = 0, systemsWithGames_ = 0, rewritten_ = 0;
    };

private:
    std::map<std::string, GameMeta> byTitle_;
};
