#pragma once

// The database layer (docs/DATABASE.md). Everything SQL lives in this folder; nothing outside it includes sqlite3.h or holds a statement.
// The callers see plain structures and these repository functions.

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace db {

class Database;   // one open file

// Opens (and migrates) the file, once per process and file. Null when it cannot be opened; the reason is in the debug log.
Database *open(const std::string &file);
// The number of the last migration applied to the file, and the highest this binary knows.
int schemaVersion(Database &database);
int supportedSchemaVersion();

std::string meta(Database &database, const std::string &name);
bool setMeta(Database &database, const std::string &name, const std::string &value);

// Runs `work` in one transaction: everything it writes is committed together, or nothing when it returns false.
class Transaction {
public:
    explicit Transaction(Database &database);
    ~Transaction();   // rolls back unless commit() succeeded
    bool ok() const { return open_; }
    bool commit();

private:
    Database &database_;
    bool open_ = false;
};

// ---- the game list (the inventory of the library)

struct Root { std::string path, probe; };
struct System {
    std::string key, name, group, core, dir;   // dir: relative to its root
    int rootId = -1;
    long count = 0;
    bool discBased = false;
};
struct Group { std::string name, key; long count = 0; };
struct FileRow {
    int rootId = 0;
    std::string path;   // relative to the root
    // For a file of a system's list only: what makes it part of a game. Files of a system with the same titleKey are one game.
    std::string title, titleKey, region, mediaKey;
    bool operator==(const FileRow &o) const { return rootId == o.rootId && path == o.path; }
};
struct GameList {
    std::vector<Root> roots;
    std::vector<System> systems;
    std::map<std::string, std::vector<Group>> groups;     // by catalogue ("arcade-manufacturers.tsv")
    std::map<std::string, std::vector<FileRow>> lists;    // by list key: a system's or a group's
};

std::vector<Root> roots(Database &database);
std::vector<System> systems(Database &database);
std::vector<Group> groups(Database &database, const std::string &catalogue);
std::vector<FileRow> files(Database &database, const std::string &listKey);
// Makes the stored game list equal to `list`, writing only the parts that differ. One transaction.
// `progress`, if given, is told how far the file lists are (0..1); it is called on the calling thread.
using Progress = std::function<void(float)>;
bool replaceGameList(Database &database, const GameList &list, const Progress &progress = Progress());

// ---- the user's lists (favorites, recently played, playlists) and version choices

struct Entry { std::string system, path, name; };
struct List {
    std::string id, kind, name, icon;
    std::vector<Entry> entries;   // in the order of the list
};
std::vector<List> lists(Database &database, const std::string &kind);
std::vector<Entry> entries(Database &database, const std::string &listId);
// Creates or replaces the list and its entries. One transaction.
bool writeList(Database &database, const List &list);
bool removeList(Database &database, const std::string &listId);

struct VersionRow { std::string system, title, path; };
std::vector<VersionRow> versionChoices(Database &database);
bool setVersionChoice(Database &database, const VersionRow &row);

// ---- settings and keys (name -> value, names "area.name") and properties (docs/DATABASE.md, section 5)

enum class Store { Options, Secrets };   // the same shape, kept apart so an export can leave the secrets out
// The entries whose name begins with `prefix`. False when they could not be read.
bool values(Database &database, Store store, const std::string &prefix, std::map<std::string, std::string> &out);
// Makes the entries under `prefix` equal to `entries` (their full names), writing only what differs. One transaction.
bool replaceValues(Database &database, Store store, const std::string &prefix, const std::map<std::string, std::string> &entries);
// One entry; an empty value removes it.
bool setValue(Database &database, Store store, const std::string &name, const std::string &value);

std::string prop(Database &database, const std::string &scope, const std::string &owner, const std::string &name);
bool setProp(Database &database, const std::string &scope, const std::string &owner, const std::string &name, const std::string &value);   // empty removes

}  // namespace db
