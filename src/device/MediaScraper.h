#pragma once

#include <cstdint>
#include <atomic>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "BoxartMisses.h"
#include "Downloader.h"
#include "GameDatabase.h"
#include "Image.h"
#include "LaunchBoxMetadata.h"
#include "LibretroIndex.h"
#include "ScreenScraperService.h"
#include "TheGamesDBClient.h"

// Fetches box art and background images for everything in the game database.
//
// Writes JPEG fallbacks plus pre-sized, uncompressed BMPs for each view. A full library uses
// more space for those variants, but the GUI can decode them without a JPEG pass or a load-time
// resize. Existing local artwork is converted during the same paced job; missing artwork is
// fetched from the network.
//
// Runs one game per step, driven from the frame loop. A download takes about a second, so
// that also sets the pace: the drive sees a small write about once a second rather than a
// continuous stream. Interrupting costs nothing — artwork that is already there is skipped,
// so the next run carries on where this one stopped.
class MediaScraper {
public:
    enum class State { Idle, Preparing, Working, Done, Failed };

    MediaScraper() = default;
    ~MediaScraper() { if (reader_.joinable()) reader_.join(); }
    MediaScraper(const MediaScraper &) = delete;
    MediaScraper &operator=(const MediaScraper &) = delete;

    struct Options {
        bool boxart = true;
        bool backgrounds = true;
        bool overwrite = false;   // off means "fill the gaps", which is also how it resumes
        // A retry from Settings -> Library -> Missing box art: ask the other sources again even when they were asked less than 30 days ago.
        bool retry = false;
        // "Reload for your region" (docs/CURATION.md, 12.8): a cover that is there is replaced when a source has one of the wanted region;
        // a chosen one stays, the replaced file is kept in media/.previous/<region>/. Box art only.
        bool reload = false;
        int maxEdge = 512;        // long side after shrinking
        // A smaller JPEG fallback for installations where the view-specific BMP has not been
        // generated yet. The normal GUI path prefers the native-size BMP variant.
        int smallMaxEdge = 300;
        int quality = 85;

        // On the card, never on the game drive. A parameter so the whole thing can be
        // exercised against scratch directories.
        std::string missesFile = kMissesFile;
        // Where Game info (LaunchBox) left the games' other names; empty = not used.
        std::string launchBoxDir = LaunchBoxMetadata::kDirectory;
    };

    // Where a cover is looked for when libretro's has none, in this order: TheGamesDB (needs the user's API key), then ScreenScraper.fr (needs the
    // user's account and the switch in Settings). Both are optional; with neither, only libretro is asked, as before. The pointers must outlive the run.
    struct Fallbacks {
        TheGamesDBClient *theGamesDb = nullptr;
        ScreenScraperService *screenScraper = nullptr;
        std::function<bool()> theGamesDbBoxart;               // Settings -> Game data -> TheGamesDB -> Use as boxart source; unset = on
        std::function<bool()> screenScraperEnabled;           // Settings -> Game data -> ScreenScraper.fr switch
        std::function<std::string()> screenScraperRegion;     // "eu" "us" "jp"
    };
    void setFallbacks(const Fallbacks &fallbacks) { fallbacks_ = fallbacks; }

    // One game the user asks for again (Missing box art): its system's database key and its path.
    struct RetryGame { std::string systemKey, path; };
    void startGames(const GameDatabase &database, const Options &options, const std::vector<RetryGame> &games);

    // The one place a chosen cover becomes the game's box art: the JPEG fallbacks and the view-sized BMPs, written over what is there (the box art
    // picker). `base` is the path without an extension (the media folder and the game's name). False when nothing could be written.
    static bool storeCover(ImagePtr image, const std::string &base);

    // `systemKeys` empty means every system in the database.
    void start(const GameDatabase &database, const Options &options,
               const std::vector<std::string> &systemKeys = {});
    // Runs the same lookup/download/optimization path for just one selected game.
    void startGame(const GameDatabase &database, const Options &options,
                   const std::string &systemKey, const std::string &gamePath);

    void step();
    void cancel();

    State state() const { return state_; }
    bool running() const { return state_ == State::Preparing || state_ == State::Working; }
    bool finished() const { return state_ == State::Done || state_ == State::Failed; }

    float progress() const;
    // Estimated remaining seconds from elapsed time and completed games, or -1 before
    // the first game is complete.
    int64_t estimatedRemainingSeconds() const;
    std::string statusLine() const;

    size_t fetched() const { return fetched_; }
    size_t prepared() const { return prepared_; }
    size_t skipped() const { return skipped_; }
    size_t missing() const { return missing_; }
    size_t replaced() const { return replaced_; }   // reload: covers of another region that made way (a part of coversFetched())
    // Covers that came from TheGamesDB or ScreenScraper (a part of fetched()).
    size_t fromOtherSources() const { return fromOthers_; }
    // What was downloaded, told apart: box art covers (also those from the other sources) and backgrounds. fetched() is the sum, plus covers made from files already there.
    size_t coversFetched() const { return coversFetched_; }
    size_t backgroundsFetched() const { return backgroundsFetched_; }
    const std::string &error() const { return error_; }

    // Where the list of titles nothing could be found for is written.
    static constexpr const char *kMissesFile = MISTER_PAT_ROOT "/logs/scrape-misses.txt";

private:
    struct Job {
        std::string path;       // the game
        std::string name;       // display name, which is also the artwork's name
        std::string mediaDir;   // where the artwork goes
        std::string base;       // the picture's path there, without its ending
        std::vector<std::string> others;   // the same in the other places that are read (GameLibrary::resolveArtwork)
    };

    bool prepareNextSystem();
    // The picture is in one of the other places. With covers on the SD card, the sizes the views need are made there when they are missing.
    bool usePictureElsewhere(const Job &job, const char *suffix);
    bool cardFull() const;
    // `base` is the destination without an extension. A box-art download also creates the
    // view-specific BMPs from the decoded source image.
    bool fetchOne(const std::string &url, const std::string &base, bool makeViewVariants);
    // The shared end of every way a cover arrives: JPEG fallbacks and view-sized BMPs from the decoded picture.
    bool storeImage(ImagePtr image, const std::string &base, bool makeViewVariants);
    // For a game scraped before `-sm.jpg` existed: makes the small copy from the full-size
    // file already on disk, no network access at all.
    bool refreshSmall(const std::string &base);
    bool prepareViewVariants(const std::string &base, ImagePtr source = nullptr,
                             bool overwrite = false);
    void noteMiss(const std::string &system, const std::string &title);
    // After a cover was stored for the job: where it came from (db::setCover), and in a reload the count of the replaced ones.
    void noteCover(const Job &job, const std::string &source, const std::string &region);
    // Copies the cover that is about to be written over to media/.previous/<region>/, once.
    void keepPrevious(const std::string &base) const;
    // A reload found no cover of the wanted region: remembered, unless a source could not be asked.
    void noteNoneInRegion(const Job &job);

    // ---- the fallback sources (libretro had no cover for the job)
    enum class FallbackStart { NotTried, Found, Pending, NotFound };
    // Asks the box art sources in the user's order (SourceOrder.h), from place `from` on, until one has the cover or ScreenScraper is out.
    FallbackStart askSources(const Job &job, const std::string &base, size_t from);
    // The picture libretro has for the game: its name in `source`'s list, empty when there is none.
    std::string libretroMatch(const Job &job, bool boxart, const LibretroIndex *&source);
    std::vector<std::string> boxartOrder_;   // fixed for a run
    size_t ssNext_ = 0;                      // where to go on when ScreenScraper has nothing
    void pollScreenScraper();
    void concludeJob(const Job &job, bool matched, bool anyWanted, bool boxartMissing);
    void finishRun();   // saves the list of titles without a cover
    bool fallbackPossible(const std::string &systemKey) const;

    State state_ = State::Idle;
    Options options_;
    const GameDatabase *database_ = nullptr;
    Downloader downloader_;
    LibretroIndex index_;
    LibretroIndex fallbackIndex_;          // the sibling system's cover list, opened on the first game the system's own list lacks
    LaunchBoxMetadata::Names launchBoxNames_;   // of the current system; empty without a Game info run
    bool fallbackTried_ = false;
    bool fallbackAvailable_ = false;

    std::vector<DatabaseSystem> systems_;
    size_t systemPosition_ = 0;
    std::string currentSystem_;
    std::string currentTitle_;

    std::vector<Job> jobs_;
    size_t jobPosition_ = 0;
    bool indexAvailable_ = false;

    size_t totalGames_ = 0;
    size_t doneGames_ = 0;
    int64_t startedAtMs_ = 0;
    size_t fetched_ = 0;
    size_t prepared_ = 0;
    size_t skipped_ = 0;
    size_t missing_ = 0;
    size_t indexFailed_ = 0;   // systems whose cover list could not be had from any source
    bool missesOpened_ = false;
    Fallbacks fallbacks_;
    BoxartMisses misses_;
    bool theGamesDbOn_ = false, screenScraperOn_ = false;        // usable in this run (configured, and for ScreenScraper switched on)
    int theGamesDbFailures_ = 0;   // answers in a row that were neither a cover nor "no such game"
    static constexpr long long kNoneSeconds = 30 * 86400;   // a reload asks again for a region no source had after this long
    static constexpr long long kRetryAfterSeconds = 12 * 3600;   // a retry leaves out what a source answered less than this ago
    bool theGamesDbStopped_ = false, screenScraperStopped_ = false;   // a limit or an error ended it for this run
    std::string theGamesDbKey_;
    bool noLibretro_ = false;       // the system being worked on has no cover set at libretro
    std::string currentKey_;        // its database key
    size_t fromOthers_ = 0;
    // The job's box art is being replaced for its region (Options::reload): only a picture of `wanted_` is taken.
    bool replacing_ = false;
    bool replaceAsked_ = false, replaceUnsure_ = false;   // some source was asked; one of them gave no clear answer
    std::string wanted_, previousRegion_;
    size_t replaced_ = 0;
    size_t coversFetched_ = 0, backgroundsFetched_ = 0;
    std::thread reader_;                           // the media folders of the system being worked on, read again (ArtworkIndex::refresh)
    std::atomic<bool> reading_{false};             // it is still at it
    // A ScreenScraper request in flight (the job is finished when it answers; the run goes on polling meanwhile).
    bool ssPending_ = false;
    unsigned ssId_ = 0;
    Job ssJob_;
    std::string ssBase_;
    bool ssMatchedBefore_ = false, ssAnyWanted_ = false;
    bool arcade_ = false;   // the system being worked on is Arcade — see prepareNextSystem()
    std::string error_;
    std::set<std::string> targetPaths_;   // a retry: only these games
};
