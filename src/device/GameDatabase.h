#pragma once

#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Paths.h"

// One system as the database records it.
struct DatabaseSystem {
    std::string key;     // directory name; also the name of this system's game list file
    std::string name;    // display name
    std::string group;   // "Consoles", "Computers", …
    std::string core;    // e.g. "_Console/PSX"
    std::string dir;     // the directory the games were found in
    size_t count = 0;    // games recorded
    size_t skipped = 0;  // of them in folders the user leaves out (SkippedFolders.h)
    size_t shown() const { return count > skipped ? count - skipped : 0; }
    bool discBased = false;
};

// One manufacturer or category of arcade games, as a catalogue line records it. Its games are
// a list in exactly the same format as a system's, under `key`.
struct DatabaseGroup {
    std::string name;    // "Capcom"
    size_t count = 0;
    std::string key;     // file name, without .tsv: "Arcade-Manufacturer-Capcom"
};

// A change to the saved Arcade lists that does not need a scan (an Extra Core was installed, updated or removed).
struct ArcadeChange {
    struct Game {
        std::string path;           // the absolute path of its .mra
        std::string manufacturer;   // empty: "(Unknown)"
        std::string category;       // empty: "(Uncategorized)"
    };
    std::vector<Game> add;               // listed under its manufacturer and category (one already listed is replaced)
    std::vector<std::string> remove;     // absolute .mra paths that must no longer be listed anywhere
};

// Which entry of the database each listed file belongs to, and what the user made of the entries (docs/CURATION.md).
struct GameEntries {
    struct Entry {
        std::string name;                  // the user's name, empty: none
        std::string title;                 // the entry's title
        std::string media;                 // the name screenshots and information are stored under, empty: the title
        std::vector<std::string> former;   // titles it also had (merged games)
    };
    std::map<std::string, std::string> files;    // absolute path -> entry id
    std::map<std::string, Entry> entries;        // entry id -> the entry
};

// The GUI's own record of what is installed, written by a scan and read back at startup.
//
// Deliberately not one big file. The catalogue is a handful of lines and is read every start;
// a system's game list is only read when that system is opened. With a few thousand games on
// one console that difference decides whether opening the Systems tab costs nothing or costs
// a second — and on a marginally powered drive, reading less is also what keeps it on the bus.
//
//   gamesdb/roots.tsv     <id> \t <mount path> \t <probe path relative to that root>
//   gamesdb/catalog.tsv   <key> \t <name> \t <group> \t <core> \t <disc> \t <count> \t <dir>
//   gamesdb/<key>.tsv     <root id> \t <path relative to that root>
//
// Arcade adds groups on top of that, because its games are browsed by manufacturer and by
// category as well as all together. A group is not a new kind of data: its list is a file of
// the very same rows, just a subset of Arcade's own, and is read with the same pathsFor().
//
//   gamesdb/arcade-manufacturers.tsv   <name> \t <count> \t <key>
//   gamesdb/arcade-categories.tsv      <name> \t <count> \t <key>
//   gamesdb/Arcade-Manufacturer-<n>.tsv, Arcade-Category-<n>.tsv   game lists as above
//
// Game paths are stored relative to a root, and the root is re-resolved every time the
// database is loaded. MiSTer hands out /media/usb0, usb1 … in the order devices appear, so
// the same drive can come back at a different mount point after a reboot. Storing relative
// paths alone would not survive that — the recorded root would still name the old place. The
// probe path is how a root is recognised again: the first game directory found on it.
class GameDatabase {
public:
    // The directory is a parameter so the class can be exercised against a scratch folder;
    // everything in the application uses the default.
    explicit GameDatabase(std::string directory = kDirectory)
        : directory_(std::move(directory)) {}
    virtual ~GameDatabase() = default;
    GameDatabase(GameDatabase &&) = default;
    GameDatabase &operator=(GameDatabase &&) = default;

    // The game list the switch asks for: the flat files, or the database (DbGameDatabase).
    static std::unique_ptr<GameDatabase> open(const std::string &directory = kDirectory);

    // Where to look when a recorded root is no longer at its old mount point. Defaults to
    // the MiSTer's own mount points, re-scanned fresh right before each fallback search (not
    // once at construction — this object is built at process startup, before a slower USB
    // drive has necessarily finished enumerating); a test can pin it to scratch directories
    // instead, which then stops the automatic re-scan.
    void setMountPoints(std::vector<std::string> points) {
        candidates_ = std::move(points);
        candidatesPinned_ = true;
    }

    virtual bool exists() const;

    // Whether a scan has to read what each ROM is (RomId.h). The flat files go by the path alone.
    virtual bool needsRomIds() const { return false; }
    using RomIds = std::map<std::string, std::string>;   // full path -> ROM id; an empty id: there was nothing to read
    // Adds the ids saved with a system's files.
    virtual void savedRomIds(const std::string &, RomIds &) const {}
    // What the scan knows already, so that finishCommit() does not ask the drive for every file again. Used up by finishCommit().
    void knowRomIds(RomIds ids) { knownRomIds_ = std::move(ids); }

    // Reads roots and catalogue only — never a game list.
    virtual bool load();

    const std::vector<DatabaseSystem> &systems() const { return systems_; }
    const std::vector<std::string> &roots() const { return roots_; }
    size_t totalGames() const;
    bool empty() const { return systems_.empty(); }

    // Roots whose drive was not found this time. Their games are unreachable, and saying so
    // is better than showing a system whose every entry fails to start.
    const std::vector<std::string> &missingRoots() const { return missingRoots_; }

    // True when a root now sits at a different mount point than when it was scanned. Worth
    // reporting: it means the drive order changed, not that anything is broken.
    bool rootsMoved() const { return rootsMoved_; }

    // Reads one system's list, on demand. Absolute paths, sorted as written.
    virtual std::vector<std::string> pathsFor(const std::string &key) const;
    // What the game list shows of it: a ROM that is there twice is listed once.
    virtual std::vector<std::string> shownPathsFor(const std::string &key) const { return pathsFor(key); }

    // The entries behind the files of a system. The flat files have none: their list goes by the names alone.
    virtual GameEntries entriesFor(const std::string &) const { return {}; }

    // Writing. Everything goes to a staging directory and is only moved into place by
    // finishCommit(), so a cancelled or failed scan leaves the working database untouched.
    bool beginWrite(const std::vector<std::string> &roots);
    bool writeSystem(const DatabaseSystem &system, const std::vector<std::string> &paths);

    // A game list that is not a system and gets no catalogue line — one Arcade manufacturer
    // or category. Same rows, same staging, same commit.
    bool writeGroupList(const std::string &key, const std::vector<std::string> &paths);
    bool writeGroupCatalog(const std::string &file, const std::vector<DatabaseGroup> &groups);

    // Reads one of the group catalogues below; empty when there is none.
    virtual std::vector<DatabaseGroup> groupsFor(const std::string &file) const;

    // Applies a change to the saved Arcade lists in place (Arcade.tsv, the manufacturer and category lists they belong to, the two group
    // catalogues and the Arcade line of the catalogue), the same files and order a scan writes. Needs a loaded database (load()). Each file is
    // replaced atomically and only when it changes; the lists go before the catalogues, so one that stops half way never names a list that
    // is missing, and the next call or scan repairs it. Games on a drive that is not connected keep their rows. `changed` says whether any
    // file was written. Returns false (lastError()) when a file could not be written or there is no database.
    virtual bool amendArcade(const ArcadeChange &change, bool *changed = nullptr);

    // Lists a game (a folder or file of the console system `systemKey`, compared without regard to case) in the saved list of that system, in
    // the place a scan would put it, and raises the system's count in the catalogue. For a game that was just put in place (a disc backup).
    // Needs a loaded database. False (lastError()) when a file could not be written. `listed` says whether the game is in the list now: false
    // when the system or the drive is not in the database (a scan will find it). Already listed: true, nothing written.
    virtual bool amendSystem(const std::string &systemKey, const std::string &gamePath, bool *listed = nullptr);

    // The opposite: takes a game (a file or a folder) out of the saved list of the console system `systemKey` and lowers the count in the catalogue.
    // For a game whose files were just deleted or renamed. `removed` says whether a row went. False (lastError()) when a file could not be written.
    virtual bool removeSystemGame(const std::string &systemKey, const std::string &gamePath, bool *removed = nullptr);

    static constexpr const char *kArcadeManufacturers = "arcade-manufacturers.tsv";
    static constexpr const char *kArcadeCategories = "arcade-categories.tsv";

    // The catalogue, stepped one system's line at a time rather than in a single call, so a
    // caller driving this from a frame loop (see LibraryScan) has something to actually show
    // while it runs and never blocks for longer than one line's worth of I/O. Call
    // beginFinish() once, then finishStep() until it returns false, then finishCommit() once
    // to make the result visible. finishWrite() is the equivalent all at once, for the tests
    // and the `--scan` CLI path, which already loop tightly with nothing to render anyway.
    bool beginFinish();
    bool finishStep();
    virtual bool finishCommit();
    bool finishWrite();
    size_t finishTotal() const { return pending_.size(); }
    size_t finishDone() const { return finishPosition_; }

    // Makes headway on deleting whatever the last `finishWrite` swapped out, one filesystem
    // operation at a time — a no-op once there is nothing left, so it is safe to call every
    // frame. Deliberately not part of `finishWrite` itself: on a card that forces a sync on
    // every write, deleting an old generation's files in one unbroken burst is exactly what
    // made this step look hung in the first place. Meant to be called from the *next* scan's
    // own stepping, where a few extra filesystem operations disappear into work that already
    // takes a while.
    void pruneOldGenerationStep();

    const std::string &lastError() const { return error_; }

    // Where MiSTer mounts things. Used both to re-resolve a moved root and, by the scanner,
    // to decide what to look at in the first place.
    static std::vector<std::string> mountPoints();

    static constexpr const char *kDirectory = MISTER_PAT_ROOT "/gamesdb";
    const std::string &directory() const { return directory_; }

protected:
    struct Root {
        std::string path;   // where it was when scanned
        std::string probe;  // a directory that must exist on it, relative to the root
    };

    bool writeList(const std::string &key, const std::vector<std::string> &paths,
                   size_t &written);
    std::string pathOf(const std::string &file) const;
    std::string stagingPathOf(const std::string &file) const;
    std::string stagingDirectory() const { return directory_ + ".new"; }
    int rootIdFor(const std::string &absolutePath) const;
    void resolveRoots(const std::vector<Root> &recorded);

    std::string directory_;
    RomIds knownRomIds_;
    std::vector<std::string> candidates_ = mountPoints();
    bool candidatesPinned_ = false;
    std::vector<std::string> roots_;        // resolved, indexed by id
    std::vector<std::string> missingRoots_;
    bool rootsMoved_ = false;

    std::vector<Root> writing_;             // roots being written, with their probes
    std::vector<DatabaseSystem> systems_;
    std::vector<DatabaseSystem> pending_;   // collected during a write
    std::string error_;

    // State held between beginFinish() and finishCommit().
    std::ofstream catalogOut_;
    size_t finishPosition_ = 0;

    // Pruning state for the previous generation's leftovers. `void *` rather than `DIR *` so
    // this header does not need <dirent.h>.
    void *pruneHandle_ = nullptr;
    bool pruneChecked_ = false;
};
