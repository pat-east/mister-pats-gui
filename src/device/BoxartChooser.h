#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Image.h"
#include "RommIndex.h"

class TheGamesDBClient;
class ScreenScraperService;
class RommClient;

// The box art picker's lookup (Game options -> Set different box art): asks every source the user has set up for the covers of ONE game and lets the
// user take one of them as the game's box art. Nothing runs by itself: a search starts when the picker opens and ends when it closes.
//
//   RomM          the cover the user's own server has for the game, first. Needs a Game info run with RomM, which tells which ROM the game is.
//   libretro      every entry of the platform's cover list that is the same title (other regions, revisions), the sibling system's list when the
//                 system's own has none. No account.
//   TheGamesDB    every front cover of the entries that match the title on the system's platform. Needs the user's API key; two API calls.
//   ScreenScraper the front covers of the regions it has (best region first, at most four), one request each at the service's pace. Needs the
//                 user's account and the switch in Settings.
//
// Work happens on one worker thread; snapshot() is cheap and is polled by the GUI. Covers arrive one at a time; each has a small picture for the grid.
// The chosen cover is decoded, shrunk and written by MediaScraper::storeCover (the JPEGs and the view BMPs of the box art run), over the old one.
class BoxartChooser {
public:
    enum class Phase { Idle, Searching, Ready, Failed };
    struct Candidate {
        std::string id;       // "lr1", "tg2", "ss0": opaque for the GUI
        std::string source;   // "RomM", "libretro", "TheGamesDB", "ScreenScraper"
        std::string note;     // region or entry title; may be empty
        ImagePtr thumb;       // at most 245 px, null if it could not be decoded
    };
    struct Snapshot {
        Phase phase = Phase::Idle;
        std::vector<Candidate> candidates;
        struct SourceState { std::string name; bool done = false; std::string problem; };
        std::vector<SourceState> sources;   // the ones that are asked, and whether each has answered (problem: why it gave nothing)
        std::string error;
        unsigned serial = 0;                // changes whenever something was added
    };
    enum class Save { Idle, Saving, Done, Failed };

    struct Request {
        std::string systemKey;   // the database key ("SNES")
        std::string title;       // the game's name as the library shows it
        std::string base;        // where its box art lives, without the extension (<dir>/media/<name>)
        std::string path;        // the game's file (to take it off the list of games without a cover)
        std::vector<std::string> versions;   // its other files: RomM may have only one of them
        bool arcade = false;
        std::string romName;     // Arcade: the ROM's zip name for ScreenScraper
        int refPlatformId = 0;   // the user's reference to a game of ScreenScraper (looked up by the caller: the picker runs on its own thread)
        long long refGameId = 0;
    };
    struct Sources {
        const RommClient *romm = nullptr;
        std::string rommDirectory = RommIndex::kDirectory;
        TheGamesDBClient *theGamesDb = nullptr;
        ScreenScraperService *screenScraper = nullptr;
        std::function<bool()> screenScraperEnabled;
        std::function<std::string()> screenScraperRegion;
    };

    explicit BoxartChooser(Sources sources);
    ~BoxartChooser();
    BoxartChooser(const BoxartChooser &) = delete;
    BoxartChooser &operator=(const BoxartChooser &) = delete;

    // Whether any source could offer a cover for this system (the Game options show the row only then).
    bool usable(const std::string &systemKey) const;

    void start(const Request &request);   // replaces a search in progress
    void cancel();                        // ends the search and removes its temporary files (a save in progress finishes)
    Snapshot snapshot() const;

    void choose(const std::string &id);   // saves that candidate as the game's box art
    Save saveState() const { return save_; }
    void resetSave() { save_ = Save::Idle; }
    // True once after a save finished: the covers of the game on disk changed.
    bool takeSaved(std::string &path);
    // Decodes a picture file, shrinks it and writes the cover's files named after `base` ("<dir>/media/<name>"), over the old ones. The file stays.
    // gamePath is the game's file, so it no longer counts as one without a cover. Used by the choice and by the API's upload.
    static bool storeFile(const std::string &file, const std::string &base, const std::string &gamePath);

    // The note libretro's file name gives ("USA", "Europe, Rev 1"): its bracketed parts. Public for the tests.
    static std::string noteFromName(const std::string &name);
    static std::string regionName(const std::string &code);   // ScreenScraper's region codes in words ("eu" -> "Europe")

private:
    struct Entry {
        Candidate shown;
        std::string url;         // to fetch the full picture from (empty when `file` is already it)
        std::string file;        // the full picture on disk (temporary), or empty
    };
    void work(unsigned generation, Request request);
    void saveWork(Entry entry, Request request, unsigned generation);
    bool stale(unsigned generation) const { return generation != generation_.load(); }
    void add(unsigned generation, Entry entry);
    void removeFiles();
    std::string tempName();

    Sources sources_;
    mutable std::mutex mutex_;
    std::atomic<unsigned> generation_{0};
    std::atomic<bool> cancel_{false};
    std::atomic<int> running_{0};   // threads still working (the destructor waits for them)
    Request request_;
    Snapshot snapshot_;
    std::vector<Entry> entries_;
    std::atomic<Save> save_{Save::Idle};
    std::string savedPath_;
    bool savedPending_ = false;
    std::atomic<unsigned> counter_{0};
};
