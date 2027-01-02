#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// An in-memory list of the file names in every box-art directory, read once. A completed
// library reload also keeps this list in the cache database for the next launch.
//
// exFAT finds a file by scanning its directory entry by entry. A system's media folder can
// hold tens of thousands of files (Game Boy Advance: about 17,000), so every lookup, and above
// all every lookup of a file that does not exist, costs tens of milliseconds on the MiSTer's
// CPU. The image loader tries several candidate names per cover; with this index it asks the
// list first and opens only files that are really there. See docs/BOXART.md.
//
// At startup a saved index is loaded if it is valid; otherwise the current directory scan is
// used. A directory that is not indexed, or a name the index cannot judge, answers "Unknown"
// and the caller falls back to asking the file system.
class ArtworkIndex {
public:
    enum class Presence { Unknown, Present, Absent };

    static ArtworkIndex &instance();
    ~ArtworkIndex();

    // Reads each directory once, in order, pausing between directories so a burst of reads does
    // not pile onto the storage at once. Replaces what was indexed before. Blocks until done.
    void build(const std::vector<std::string> &directories, bool persistWhenDone = false);
    // Same, on a background thread (used on reload so the screen stays responsive). The old
    // contents are dropped first; until the new ones arrive every answer is "Unknown".
    void buildAsync(std::vector<std::string> directories);
    // Load the saved index if it is valid for the current library. Returns false when there is none
    // or it is of other folders, so the caller can use build() as fallback.
    bool loadPersistent(const std::vector<std::string> &directories);
    void clear();
    // Reads these directories again (files may have been moved or deleted since). One that cannot be read is no longer indexed: the file
    // system is asked. Does nothing while a scan runs, which reads them anyway. Blocks; for a worker.
    void refresh(const std::vector<std::string> &directories);

    Presence lookup(const std::string &filePath) const;
    // A file was just written (scraper, preparation): treat its name as present.
    void noteFile(const std::string &filePath);
    // Store the list for the next launch now. noteFile() only changes the memory; the saved index is otherwise written
    // when a library reload ends, so a cover set by hand (box art picker, API) would be "absent" after a restart.
    // Does nothing while a scan runs: it would store a half-read list, and the scan stores its own result when it ends.
    bool persistNow() const;

private:
    void stopWorker();
    void scan(const std::vector<std::string> &directories, unsigned generation,
              bool persistWhenDone);
    bool savePersistent() const;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::unordered_set<std::string>> directories_;
    size_t names_ = 0;
    std::thread worker_;
    std::atomic<unsigned> generation_{0};
    std::atomic<bool> scanning_{false};
};
