#pragma once

// The user's own game playlists (docs: _vnext/vnext.md, "Game playlists"). Favorites (favorites.txt) and Recently played
// (history.txt) are separate, built-in lists and are not stored here; this class holds the lists the user makes.
//
// One playlist = one id (8 lowercase hex characters, never shown) and two files in kDefaultDir:
//   <id>.title.txt   line 1 the name, line 2 the icon. The existence marker: a games file without it is an orphan and ignored.
//   <id>.games.txt   one entry per line, "system<TAB>path<TAB>name" (the favorites.txt line format).
// Adding a game appends one line; removing games rewrites that one file (temp file + rename); rename / icon rewrite only the
// title file. Nothing is written unless something changed. A failed write leaves the old file and the list as it was.
//
// Every list is read once (load) and kept in memory: the entries in order plus a hash set of the paths, so "is this game in
// the list" and add are O(1). Nothing here is called per frame from the render path.

#include "Favorites.h"   // FavoriteEntry
#include "Paths.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace db { class Database; }

class Playlists {
public:
    struct List {
        std::string id, name, icon;
        std::vector<FavoriteEntry> entries;
        std::unordered_set<std::string> paths;
    };

    enum class Result { Ok, Empty, TooLong, Exists, Reserved, BadIcon, NotFound, Duplicate, WriteFailed };

    static constexpr const char *kDefaultDir = MISTER_PAT_ROOT "/playlists";
    static constexpr size_t kMaxNameChars = 32;
    static constexpr const char *kDefaultIcon = "images";

    explicit Playlists(const std::string &dir = kDefaultDir) : dir_(dir) {}

    // Reads every playlist of the directory (title file = existence). A missing directory is no playlists. Damaged lines are skipped.
    void load();
    // Writes the lists held into the database (the take-over of the flat files).
    bool storeIn(db::Database &database) const;

    // The lists, by name (case-insensitive, ties by id). Pointers and references are valid until the next change.
    const std::vector<List> &lists() const { return lists_; }
    const List *find(const std::string &id) const;
    bool contains(const std::string &id, const std::string &path) const;
    // The ids of the lists that hold this path.
    std::vector<std::string> listsContaining(const std::string &path) const;
    // Rises with every change, so a cache of something derived from the lists knows when to rebuild.
    unsigned generation() const { return generation_; }

    // The name rules: trimmed, 1-32 characters, no control characters, not "Favorites" or "Recently played", unique ignoring case
    // (ignoreId: the list being renamed). On Ok, `clean` is the trimmed name.
    Result checkName(const std::string &name, std::string &clean, const std::string &ignoreId = std::string()) const;

    Result create(const std::string &name, const std::string &icon, std::string &idOut);
    Result rename(const std::string &id, const std::string &name);
    Result setIcon(const std::string &id, const std::string &icon);
    Result remove(const std::string &id);

    Result add(const std::string &id, const std::string &system, const std::string &path, const std::string &name);
    // Drops every entry with one of these paths (all versions of a game). Ok also when none was in the list.
    Result removePaths(const std::string &id, const std::vector<std::string> &paths);

    static bool isReservedName(const std::string &lowerName);

private:
    List *findMutable(const std::string &id);
    void sortLists();
    std::string titlePath(const std::string &id) const { return dir_ + "/" + id + ".title.txt"; }
    std::string gamesPath(const std::string &id) const { return dir_ + "/" + id + ".games.txt"; }
    bool writeTitle(const List &list) const;
    bool writeGames(const List &list) const;
    bool useDatabase() const;
    static bool writeToDatabase(db::Database &database, const List &list);

    std::string dir_;
    std::vector<List> lists_;
    unsigned generation_ = 0;
};
