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

// Another value: another process has written to the file since (or the file was replaced), so what was built from it may be outdated.
// This connection's own writes leave it as it is. Cheap (PRAGMA data_version).
std::string changeStamp(Database &database);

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
struct Identity { std::string path, game, romId; std::vector<std::string> former; };   // former: the games merged into `game`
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
// Lost files that are back where they were, with the same ROM, are listed again without a scan. Returns how many.
long recoverFiles(Database &database);
enum class Forget { Done, NoSuchFile, NotLost, Failed };
struct Forgotten {
    bool gameRemoved = false;   // it was the game's only file: the game and what the user did with it are gone
    bool userData = false;      // the game had some
    long listEntries = 0;       // favorite, playlist and recently played entries that are dropped
};
// The user's "forget": the lost file `file` of game `game` leaves the database. No file on the card is touched and it cannot be
// undone. `dryRun`: only says what it would do.
Forget forget(Database &database, const std::string &game, long long file, bool dryRun, Forgotten &out);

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
// The user's order of the sources (tbl_source_priority), by kind: the sources in order with their switch. No rows: the default order.
struct SourceRow { std::string source; bool on = true; };
std::map<std::string, std::vector<SourceRow>> sourceOrders(Database &database);
bool writeSourceOrder(Database &database, const std::string &kind, const std::vector<SourceRow> &rows);   // no rows: back to the default
// The folders left out of the GUI, by system key (device/SkippedFolders.h). setSkippedFolders replaces a system's.
// Where a game file's cover came from (docs/CURATION.md, 12.8), kept per file in tbl_game_media. `path` is the game file's; a file the
// database does not know has no record. `region`: codes as in RegionOrder.h ("eu", "us,eu", "wor"), empty when the source did not say.
struct Cover { std::string source, region; bool chosen = false; };
bool coverOf(Database &database, const std::string &path, Cover &out);   // false: nothing recorded
bool setCover(Database &database, const std::string &path, const Cover &cover);
// "No source had a cover of `region` for this file", remembered with the time so a reload does not ask again at once.
bool coverNoneSince(Database &database, const std::string &path, const std::string &region, long long since);
bool setCoverNone(Database &database, const std::string &path, const std::string &region, long long at);

std::map<std::string, std::vector<std::string>> skippedFolders(Database &database);
bool setSkippedFolders(Database &database, const std::string &system, const std::vector<std::string> &folders);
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

// ---- curation: what the user changed about the games (docs/CURATION.md, "Lists follow the entry" and "Rename, merge, split")

// What the game list needs to show the entries of a system as the database has them.
struct ListedFile { int rootId = 0; std::string path, game; };   // path: relative to the root
struct ListedGame {
    std::string name;      // the user's name, empty: none
    std::string title;     // what a merge or split fixed, else the first title a scan found
    std::string media;     // the name screenshots and information are stored under, empty: the title
    std::string former;    // titles the game also had, one per line (merged games): for search
};
struct Listing { std::vector<ListedFile> files; std::map<std::string, ListedGame> games; };
Listing listing(Database &database, const std::string &systemKey);

struct GameTitle { std::string title, source, region; };
struct GameFile {
    long long file = 0;
    std::string path, romId, region, release, state;   // path: full
    int revision = 0;
    bool preferred = false;
};
// Which entry of an online source a game is, as the user said (tbl_game_ref). ScreenScraper: "<platform>:<game>", "75:120704".
struct GameRef { std::string source, ref; };
struct CuratedGame {
    std::string id, system, systemKey, title, name;   // title: what is shown; name: the user's, empty: none
    long long rev = 0;
    std::vector<GameTitle> titles;
    std::vector<GameFile> files;
    std::vector<std::string> mergedIds;   // games merged into this one
    std::vector<GameRef> refs;            // one per source; a merged game's counts when this one has none
};
// One game; an id that was merged into another answers with that one. False when there is none.
bool curatedGame(Database &database, const std::string &id, CuratedGame &out);

enum class Curate { Done, NoSuchGame, NoSuchFile, SameGame, OtherSystem, Stale, NothingLeft, BadName, NoSuchEdit, AlreadyUndone, ChangedSince, Failed };

struct Change {
    bool dryRun = false;      // everything is worked out, nothing is kept
    long long rev = -1;       // the game's rev the request was based on; -1: not said
    std::string actor;        // "api"
};
struct Outcome {
    std::string batch;                  // the change in the log; empty for a dry run or when nothing changed
    CuratedGame game;                   // the game afterwards (a merge: the base; a split: the one that stays)
    CuratedGame other;                  // a split: the new game
    std::string titleBefore;
    std::string preferred;              // a merge: the preferred file afterwards
    std::string droppedName, droppedPreferred;   // a merge: what the added game had and the base replaces
    long listEntriesRemoved = 0;        // a merge: the second entry of a game in one list
    std::vector<std::string> warnings;  // "split_folder"
};
// The user's name for a game; empty takes it away. 1 to 120 characters, one line.
Curate setGameName(Database &database, std::string id, std::string name, const Change &change, Outcome &out);
// Sets the user's reference of a game to a source; empty takes it away. Scans and fetches never change it.
Curate setGameRef(Database &database, std::string id, const std::string &source, const std::string &ref, const Change &change, Outcome &out);
// The user's reference of the game a file belongs to (path: full), empty: none.
std::string gameRef(Database &database, const std::string &path, const std::string &source);
// The version a plain start takes: a file of the game (GameFile::file), 0 for no choice. The same value the GUI's own version choice writes.
Curate setPreferredFile(Database &database, std::string id, long long file, const Change &change, Outcome &out);
// Adds the game `add` to the game `base`. The base keeps its id, title and preferred version; without one, a file of its own becomes preferred
// (regionOrder: "us,eu,jp").
Curate mergeGames(Database &database, std::string base, std::string add, const std::string &regionOrder, const Change &change,
                  Outcome &out, long long addRev = -1);
// Moves `files` (GameFile::file) of a game into a new one, named `name` if given.
Curate splitGame(Database &database, std::string id, const std::vector<long long> &files, const std::string &name, const Change &change,
                 Outcome &out);

struct EditBatch {
    std::string batch, kind, actor, game, other;   // kind: "rename", "merge", "split", "reference", "preferred"; other: the added or new game
    std::string before, after;                     // rename: the titles; reference: the refs; preferred: the paths
    long long at = 0;
    bool undone = false;
};
std::vector<EditBatch> edits(Database &database, const std::string &game, long offset, long limit, long &total);   // newest first
// Puts a change back, when no later one touched its games. (The ids are taken by value: they may come from `out`, which is cleared first.)
Curate undoEdit(Database &database, std::string batch, const Change &change, Outcome &out);
// What looks like one game in two entries (kind "merge": two games, the first proposed as base) or like several in one ("split": one game, its
// files grouped by who their names say made them). All of them, by system and title; nothing is changed by asking.
struct SuggestedFile { long long file = 0; std::string name; };
struct SuggestedGame { std::string id, title; long long rev = 0; std::vector<SuggestedFile> files; };
struct SuggestedGroup { std::string label; std::vector<long long> files; std::string name; };   // name: proposed for the new game
struct Suggestion {
    std::string id, kind, reason, systemKey, system;   // reason: "same_title", "spelling", "article", "numerals", "publishers", "hack"
    bool dismissed = false, bothMsu = false;
    std::vector<SuggestedGame> games;
    std::vector<SuggestedGroup> groups;
};
std::vector<Suggestion> suggestions(Database &database);
// "Do not suggest this again", and back. NoSuchGame: there is no such suggestion.
Curate dismissSuggestion(Database &database, const std::string &id, bool dismissed);

// Counts the curation changes, so that the GUI knows when to build its lists again.
std::string curationSeq(Database &database);

}  // namespace db
