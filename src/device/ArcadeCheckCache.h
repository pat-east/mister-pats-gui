#pragma once

#include <string>
#include <unordered_map>

#include "MraFile.h"

// What the Arcade check found for each .mra, kept between scans so a game whose files have not changed is not read again. A record is valid while
// its fingerprint (MraFile::fingerprint: the .mra, the cores folder, every ROM zip it could use) is the same; anything new or changed is checked again.
// One entry per game in the cache database (db/Cache.h); none, or records of another rule, simply means "check everything".
class ArcadeCheckCache {
public:
    // Replaces the content with the saved records.
    void load();

    // Fills coreFound, coreFile, romFound and romCrcOk of `entry` from a record with the same fingerprint, and keeps the record for save().
    bool lookup(ArcadeEntry &entry, const std::string &fingerprint);

    // Remembers what the check found for `entry`.
    void store(const ArcadeEntry &entry, const std::string &fingerprint);

    // Writes the records used or stored since load() (games that are gone drop out). False when they could not be written.
    bool save() const;
    // "Clear MRA cache": forgets every record.
    static bool clear();

    size_t size() const { return current_.size(); }

private:
    struct Record {
        std::string fingerprint;
        bool coreFound = false;
        std::string coreFile;
        bool romFound = false;
        bool romCrcOk = false;
    };

    static bool plain(const std::string &s);

    std::unordered_map<std::string, Record> loaded_;   // as saved
    std::unordered_map<std::string, Record> current_;  // used or stored in this scan
};
