#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ArcadeScan.h"
#include "CoreIndex.h"
#include "GameDatabase.h"
#include "RomId.h"
#include "SystemCatalog.h"

// Builds the game database by walking the drives.
//
// Runs in steps rather than in one pass, and the steps are coarse on purpose: one system per
// call. That keeps the interface responsive and, more importantly, leaves gaps between reads.
// Walking a large library flat out is precisely what pulls a marginally powered USB drive off
// the bus — the reason the whole index exists in the first place.
class LibraryScan {
public:
    enum class State { Idle, Discovering, Scanning, Writing, Done, Failed };

    struct ProgressItem {
        std::string name;
        std::string status;
        bool active = false;
        bool done = false;
    };

    // The database directory is a parameter so a scan can be run against a scratch folder
    // during testing; the application uses the default.
    explicit LibraryScan(const std::string &databaseDirectory = GameDatabase::kDirectory)
        : LibraryScan([databaseDirectory] { return GameDatabase::open(databaseDirectory); }) {}
    // `open` is asked again at every start: which side the game list is on can change while the GUI runs (the library update).
    explicit LibraryScan(std::function<std::unique_ptr<GameDatabase>()> open)
        : open_(std::move(open)), databaseOwner_(open_()), database_(databaseOwner_.get()) {}
    // A scan into a given game list: tests and device checks of the database side.
    explicit LibraryScan(std::unique_ptr<GameDatabase> database) : databaseOwner_(std::move(database)), database_(databaseOwner_.get()) {}

    // Roots are found automatically when none are given. `systemKeys` (database keys, compared without regard to case; "Arcade" is one of them) limits
    // the scan to those systems: only their folders are read, only their lists are rebuilt, and every other system (and Arcade, unless it is named)
    // is carried over from the saved game list unchanged. It needs that saved list, with every one of its drives connected; otherwise the scan fails
    // with a message that says so (a scan of everything has no such need). Empty: everything, as always.
    // `depth`: how many folder levels below a system's folder are read (1: the folder and the folders directly in it, as always; the disc systems read
    // at least three). Only the scan walks the folders, never browsing.
    void start(const std::vector<std::string> &roots = {}, const std::vector<std::string> &systemKeys = {}, unsigned depth = 1);
    // First-use sample with bounded titles per console and working Arcade entries.
    void startJumpStart(const std::vector<std::string> &roots = {},
                        size_t maxTitlesPerSystem = 20, size_t maxArcadeTitles = 20);

    // Settings -> Cores, Arcade: true = list every .mra without the core / ROM check. Asked when a scan reaches Arcade; unset = check.
    std::function<bool()> skipArcadeVerification;
    // Settings -> Cores -> Clear MRA cache: forgets what earlier scans found for each .mra. False: the file is there and could not be removed.
    static bool clearArcadeCache();

    // Where Arcade ROM zips are looked for, in order. Left alone, this is MiSTer's own order
    // for the roots being scanned; only a test with scratch folders has a reason to set it.
    void setRomSearchOrder(std::vector<std::string> order) { romSearchOrder_ = std::move(order); }

    // One unit of work. Call until `finished()`.
    void step();

    void cancel();

    State state() const { return state_; }
    // Writing belongs in here too — App only calls step() while this is true, and without
    // it the catalogue write this state exists to run is never actually reached: state_
    // becomes Writing and then nothing ever calls step() again to act on it.
    bool running() const {
        return state_ == State::Discovering || state_ == State::Scanning ||
              state_ == State::Writing;
    }
    bool finished() const { return state_ == State::Done || state_ == State::Failed; }

    float progress() const;          // 0 … 1
    std::string statusLine() const;  // what to show while it works

    // A partial scan: the names of the systems it rebuilt (the others were carried over); empty for a scan of everything.
    std::vector<std::string> rebuiltSystems() const {
        std::vector<std::string> names;
        if (!partial()) return names;
        for (const CatalogEntry &entry : queue_) names.push_back(entry.name);
        if (hasArcade_) names.push_back("Arcade");
        return names;
    }
    size_t systemsFound() const { return written_; }
    size_t gamesFound() const { return games_; }
    const std::vector<ProgressItem> &progressItems() const { return progressItems_; }
    const std::string &error() const { return error_; }

    // The volumes worth looking at: the SD card plus whatever USB volumes are mounted.
    static std::vector<std::string> detectRoots() { return GameDatabase::mountPoints(); }

private:
    std::vector<std::string> scanOne(const CatalogEntry &system) const;
    void startWithLimits(const std::vector<std::string> &roots, size_t maxTitlesPerSystem,
                         size_t maxArcadeTitles, const std::vector<std::string> &systemKeys = {}, unsigned depth = 1);
    void finishSystem(size_t titles);
    std::unique_ptr<romid::Cache> ids_;   // what each ROM is (RomId.h), read as the scan goes
    std::vector<std::string> identify_;   // the files of the current system
    size_t identified_ = 0;
    GameDatabase::RomIds romIds_;          // of the files read, and the saved ones of the systems carried over
    bool carryOverStep();   // one saved list copied into the new database (a partial scan); false once nothing is left
    bool partial() const { return !onlyKeys_.empty(); }
    void fail(std::string message);

    // Arcade is scanned after the ordinary systems, and differently: its games are the
    // .mra files under every volume's _Arcade folder, at any depth, and have no single core.
    // Only the ones that can actually start are recorded — the same core / ROM zip / CRC
    // check the Arcade Games diagnostic table shows, done by the same ArcadeScan.
    //
    // Sorts out which of those games to keep, writes the Arcade system itself, and queues one
    // list per manufacturer and per category. The queue is then written one file per step,
    // like everything else here: on a card that syncs every write, a few hundred small files
    // in one unbroken burst is exactly what made an earlier rebuild look hung.
    bool prepareArcade();     // false when the database write failed
    bool writeArcadeStep();   // one file; false once nothing is left to write

    struct ArcadeList {
        std::string key;
        std::vector<std::string> paths;
    };
    std::vector<ArcadeList> arcadeLists_;
    size_t arcadeListsDone_ = 0;
    std::vector<DatabaseGroup> manufacturers_;
    std::vector<DatabaseGroup> categories_;
    bool arcadePrepared_ = false;
    bool hasArcade_ = false;
    size_t maxTitlesPerSystem_ = 0;
    unsigned depth_ = 1;   // folder levels read below a system folder (start())
    // A partial scan: the systems to rebuild (lower case), and what is carried over from the saved list while it runs.
    std::vector<std::string> onlyKeys_;
    std::vector<DatabaseSystem> carry_;
    size_t carryPosition_ = 0;
    bool carryArcadeGroups_ = false;
    // Timing, logged per phase (docs: what takes the time in a scan).
    long long scanStartedMs_ = 0, phaseStartedMs_ = 0;
    size_t maxArcadeTitles_ = 0;
    std::vector<ProgressItem> progressItems_;

    State state_ = State::Idle;
    std::function<std::unique_ptr<GameDatabase>()> open_;   // empty: the game list was given
    std::unique_ptr<GameDatabase> databaseOwner_;   // the database, or the flat files while it is not in use
    GameDatabase *database_;
    CoreIndex cores_;
    std::vector<std::string> roots_;
    std::vector<CatalogEntry> queue_;
    std::vector<CatalogEntry> rivals_;   // the other folders of systems found twice (see SystemCatalog::discover)
    size_t position_ = 0;
    size_t written_ = 0;
    size_t games_ = 0;
    std::vector<std::string> romSearchOrder_;
    bool arcadeStarted_ = false;
    ArcadeScan arcade_;
    bool arcadeSkipped_ = false;
    size_t arcadeKept_ = 0;   // working games recorded
    bool writeStarted_ = false;   // whether beginFinish() has been called for this Writing pass
    std::string current_;
    std::string error_;
};
