#pragma once

// Installs, inspects, updates and removes Extra cores (ExtraCoreCatalog.h). The rules (concept: _vnext/EXTRA-CORES.md):
//  - everything is downloaded to a staging folder and verified (exact size, SHA-256) before the card is touched;
//  - the GUI owns exactly the files of its record (`mister-pat/extras/<id>/INSTALLED`): updates and removal touch those and
//    nothing else; game data, saves and settings are never written;
//  - a file that is already there and is not ours is never replaced silently (Refused with the list, unless the caller says so;
//    then the old one is kept in `mister-pat/extras/<id>/previous/`);
//  - identical files are adopted without being rewritten (a core installed by hand);
//  - no retry, no resume by itself, one write per changed file, removal of the old file before the new one goes in.
// The engine functions are synchronous and take the card's root as a parameter (tests use a temporary directory); the worker
// class below runs them off the GUI thread.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ExtraCoreCatalog.h"

namespace extracores {

constexpr const char *kDefaultRoot = "/media/fat";

enum class FileState { Missing, Identical, Different };   // against the pinned file (size first, then SHA-256)

enum class Installation {
    NotInstalled,     // none of the files is there
    Ready,            // every file is the pinned one
    Adoptable,        // every file is the pinned one but there is no record: installed by hand
    Partial,          // some files are the pinned ones, the rest is missing, no record
    Different,        // a file is there and is not the pinned one, no record: another version, or the user's own
    UpdateAvailable,  // recorded and untouched, but not the pinned version
    Damaged,          // recorded, and a file was changed or removed since
};

struct FileStatus {
    std::string dest;
    FileState state = FileState::Missing;
};

struct Status {
    Installation installation = Installation::NotInstalled;
    std::string installedVersion;      // from the record; empty without one
    std::vector<FileStatus> files;
    bool ours() const { return !installedVersion.empty(); }   // a record exists
};

enum class Phase { Checking, Downloading, Verifying, Installing };
enum class Outcome { Ok, Cancelled, Refused, Failed };

struct Result {
    Outcome outcome = Outcome::Failed;
    std::string message;                 // plain words, for the Details line
    std::vector<std::string> conflicts;  // Refused: the files that are there and are not ours
    std::vector<std::string> kept;       // uninstall: files left alone because they were changed
    std::vector<std::string> shared;     // uninstall: files left alone because another installed entry uses them
};

// Fetches one catalog file to `destination`. The default uses VerifiedDownloader (curl/wget with the certificate bundle).
using Fetch = std::function<bool(const File &file, const std::string &destination, const std::atomic<bool> &cancel,
                                 const std::function<void(uint64_t)> &progress, std::string &error)>;
Fetch defaultFetch();

struct Options {
    std::string root = kDefaultRoot;
    bool replaceDifferent = false;           // allow replacing files that are there and are not ours (old copy kept in previous/)
    Fetch fetch;                             // required
    const std::atomic<bool> *cancel = nullptr;
    // index of the file being handled among those that have to be written, how many there are, bytes of the current file so far, its size
    std::function<void(Phase, size_t index, size_t count, uint64_t bytes, uint64_t fileSize)> progress;
    uint64_t minFreeBytes = 0;               // tests: pretend the card has this much free; 0: ask the file system
};

// Reads the record and compares the files. No write.
Status inspect(const Entry &entry, const std::string &root, const std::atomic<bool> *cancel = nullptr);

// Installs or updates to the pinned version (and adopts identical files). Cancel is honoured until the first file goes in.
Result install(const Entry &entry, const Options &options);

// Removes the files of the record that are still as installed (as recorded, or as pinned); changed ones stay (reported in `kept`).
// A file that the record of another installed entry lists too stays (reported in `shared`).
Result uninstall(const Entry &entry, const std::string &root);

// Where the record, the staging area and the previous generation live.
std::string recordPath(const std::string &root, const std::string &id);
std::string stagePath(const std::string &root, const std::string &id);
std::string previousPath(const std::string &root, const std::string &id);

// ---- Worker: one task at a time, off the GUI thread.

class ExtraCoreInstaller {
public:
    enum class Task { None, Inspect, Install, Uninstall };
    enum class State { Idle, Working, Done, Failed, Cancelled, Refused };

    struct Snapshot {
        Task task = Task::None;
        State state = State::Idle;
        std::string entryId;
        Phase phase = Phase::Checking;
        size_t fileIndex = 0, fileCount = 0;
        uint64_t bytes = 0, fileBytes = 0;   // the current file: bytes so far and its size
        Result result;                   // valid when the task has ended
        bool busy() const { return state == State::Working; }
    };

    // `catalog` (tests) must outlive the installer; null: the catalog that ships with the release.
    explicit ExtraCoreInstaller(std::string root = kDefaultRoot, Fetch fetch = defaultFetch(), const std::vector<Entry> *catalog = nullptr);
    ~ExtraCoreInstaller();
    ExtraCoreInstaller(const ExtraCoreInstaller &) = delete;
    ExtraCoreInstaller &operator=(const ExtraCoreInstaller &) = delete;

    // False when another task runs or the id is unknown.
    bool requestInspection(const std::string &entryId);
    bool startInstall(const std::string &entryId, bool replaceDifferent);
    bool startUninstall(const std::string &entryId);
    void cancel();

    Snapshot snapshot() const;
    // The latest inspection of an entry (kept after the task ends); NotInstalled with no files when never inspected.
    bool statusOf(const std::string &entryId, Status &out) const;

private:
    bool begin(Task task, const std::string &entryId, bool replace);
    void run(Task task, Entry entry, bool replace);

    std::string root_;
    Fetch fetch_;
    const std::vector<Entry> *catalog_;
    mutable std::mutex mutex_;
    Snapshot snapshot_;
    std::map<std::string, Status> statuses_;
    std::atomic<bool> cancel_{false};
    std::thread worker_;
};

}  // namespace extracores
