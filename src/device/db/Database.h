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
// Called with a file of an older revision before open() sets it aside, so that what the user has in it can be written out. It must not
// call open(). One hook per program.
using BeforeSetAside = void (*)(Database &old, const std::string &file);
void onSetAside(BeforeSetAside hook);
// The number of the last migration applied to the file, and the highest this binary knows.
int schemaVersion(Database &database);
int supportedSchemaVersion();

std::string meta(Database &database, const std::string &name);
bool setMeta(Database &database, const std::string &name, const std::string &value);

// Everything written while it lives is committed together by commit(), or not at all. `durable`: the commit is on the card when it
// returns (synchronous=FULL, docs/DATABASE.md, 8), for what the user did. Without effect inside another transaction.
class Transaction {
public:
    explicit Transaction(Database &database, bool durable = false);
    ~Transaction();   // rolls back unless commit() succeeded
    bool ok() const { return open_; }
    bool commit();

private:
    Database &database_;
    bool open_ = false;
    bool durable_ = false;
};

// How many durable commits this process has made (tests).
long durableCommits(Database &database);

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
    // For a file of a system's list only. `group`: the files the game list shows as one game carry the same value (empty: the titleKey
    // says it). `title` is that game's name; `region`, `release` ("beta", "proto", "demo", "sample", empty: a release) and `revision`
    // (0: none) are what the file's own name says.
    std::string title, titleKey, region, mediaKey, group, release, romId;   // romId: what the ROM is (RomId.h), empty: not read
    int revision = 0;
    bool operator==(const FileRow &o) const { return rootId == o.rootId && path == o.path; }
};
struct GameList {
    std::vector<Root> roots;
    std::vector<System> systems;
    std::map<std::string, std::vector<Group>> groups;     // by catalogue ("arcade-manufacturers.tsv")
    std::map<std::string, std::vector<FileRow>> lists;    // by list key: a system's or a group's
    // For finding moved files (docs/CURATION.md, 3.8 and 3.9). `fingerprint(algorithm, full path)`: empty when it cannot be taken.
    // `mounted(root path)`: false for a drive that is not there; its files are offline, not missing. Both may be empty.
    std::function<std::string(const std::string &, const std::string &)> fingerprint;
    std::function<bool(const std::string &)> mounted;
};

std::vector<Root> roots(Database &database);
std::vector<System> systems(Database &database);
std::vector<Group> groups(Database &database, const std::string &catalogue);
std::vector<FileRow> files(Database &database, const std::string &listKey);
// Every file that is there, with its game and its ROM id (empty: none). `path` is the full path.
struct Identity { std::string path, game, romId; };
std::vector<Identity> identities(Database &database);
// Makes the stored game list equal to `list`, writing only the parts that differ. One transaction.
// `progress`, if given, is told how far the file lists are (0..1); it is called on the calling thread.
using Progress = std::function<void(float)>;
bool replaceGameList(Database &database, const GameList &list, const Progress &progress = Progress());

// ---- fingerprints (the hash job)

struct HashTask { long long file = 0; std::string path, algorithm; };   // full path
// Up to `limit` fingerprints that are not taken yet: "fp1" (and "arc1" of an MRA) for every file that is there, "crc32" for the files
// of a game the user has done something with.
std::vector<HashTask> hashTasks(Database &database, size_t limit);
// An empty value is remembered as "cannot be taken". One transaction.
bool storeHashes(Database &database, const std::vector<std::pair<HashTask, std::string>> &values);
void hashProgress(Database &database, long &hashed, long &files);

// ---- files the library lost (docs/CURATION.md, part 5: the states and `locate`)

struct Candidate { std::string path, reason; };
struct LostFile {
    long long file = 0;
    std::string game, system, title, path, state;   // state: "missing", "offline", "ambiguous", "proposal"
    bool userData = false;
    std::vector<Candidate> candidates;
};
std::vector<LostFile> lostFiles(Database &database);
struct Target { std::string path, title; bool userData = false; };
// What the lost file of `game` could be: the listed files of its system that hold `query` in their path, the newest game first.
// False when there is no such game.
bool locateTargets(Database &database, const std::string &game, const std::string &query, size_t limit, std::vector<Target> &out);

enum class Locate { Done, NoSuchFile, NotLost, NoSuchTarget, OtherSystem, TargetHasUserData };
// The lost file `file` of game `game` is the listed file `path` (full path): the game, with what the user did, takes that place, and
// the entry the last scan had made for that path is dropped. `dryRun`: only says whether it would.
Locate locate(Database &database, const std::string &game, long long file, const std::string &path, bool dryRun);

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
