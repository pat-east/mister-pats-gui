#pragma once

#include "Paths.h"

#include <string>
#include <vector>

namespace db { class Database; }

struct HistoryEntry {
    std::string system;
    std::string path;
    std::string name;
};

// Recently played games, newest first.
class History {
public:
    bool load(const std::string &file = kDefaultFile);
    bool save() const;
    // Writes the entries held into the database (the take-over of the flat file).
    bool storeIn(db::Database &database) const;

    void remember(const std::string &system, const std::string &path, const std::string &name);
    // Drops every entry with one of these paths. True when something was removed.
    bool forget(const std::vector<std::string> &paths);
    std::string mostRecentVersion(const std::string &system, const std::string &name,
                                  const std::vector<std::string> &candidates) const;

    const std::vector<HistoryEntry> &entries() const { return entries_; }
    size_t size() const { return entries_.size(); }

    static constexpr const char *kDefaultFile = MISTER_PAT_ROOT "/history.txt";
    static constexpr size_t kMaxEntries = 40;

private:
    std::vector<HistoryEntry> entries_;
    std::string file_ = kDefaultFile;
};
