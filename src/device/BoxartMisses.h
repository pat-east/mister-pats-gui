#pragma once

#include <map>
#include <string>
#include <vector>

#include "Paths.h"

// The titles no box art could be found for, and which sources were asked when. Kept in one small
// tab-separated file on the card (never on a game drive):
//
//   <system key> TAB <title> TAB <game path> TAB <source>=<epoch>;<source>=<epoch>...
//
// Sources are "libretro", "thegamesdb" and "screenscraper". The time per source is what keeps the
// shared services gentle: a title one of them found nothing for is not asked there again for 30 days
// unless the user retries it. The list is what Settings -> Library -> Missing box art shows.
class BoxartMisses {
public:
    static constexpr const char *kFile = MISTER_PAT_ROOT "/boxart-misses.tsv";
    static constexpr long long kRememberDays = 30;

    struct Entry {
        std::string system, title, path;
        std::map<std::string, long long> tried;   // source -> when it was asked (epoch seconds)
    };

    explicit BoxartMisses(std::string file = kFile) : file_(std::move(file)) {}

    // Reads the file; a missing or unreadable one gives an empty list. Lines that are not understood are dropped.
    void load();
    // Writes the file atomically when something changed since load() / the last save().
    bool saveIfChanged();

    const std::vector<Entry> &entries() const { return entries_; }
    const Entry *find(const std::string &path) const;
    // True when `source` was asked about this game less than kRememberDays ago (a time in the future counts as stale).
    // `maxAgeSeconds` shortens that: a retry only asks again what was last asked longer ago than this.
    bool askedRecently(const std::string &path, const std::string &source, long long now, long long maxAgeSeconds = 0) const;

    // Notes that `source` was asked about the game and had nothing (adds the entry, or the source to it).
    void noteMiss(const std::string &system, const std::string &title, const std::string &path, const std::string &source, long long now);
    // The game has its cover now (or the user removed the game): forget it.
    void remove(const std::string &path);

    size_t pendingChanges() const { return changes_; }

    // For tests and the settings page.
    static std::string serialize(const std::vector<Entry> &entries);
    static bool parseLine(const std::string &line, Entry &out);

private:
    std::string file_;
    std::vector<Entry> entries_;
    size_t changes_ = 0;
};
