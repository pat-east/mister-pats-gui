#pragma once

#include "SourceMatch.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "ScreenScraperCache.h"
#include "ScreenScraperSettings.h"

class JsonValue;

// Finds and fetches the preview video of one game from ScreenScraper.fr, on one worker thread.
// Nothing here runs on the render or input path.
//
// What it does for a request: look the game up by title and system (never by ROM hash, never by
// title alone), remember the answer in the cache, download the video, check it, and report each
// step so the screen can say what is going on. The rules for the shared service are built in:
//
//   - one request at a time, at least 1.3 s apart;
//   - no automatic retries. A rate limit (429) pauses requests for a minute, an exhausted daily
//     quota (430, 431) for the rest of the session, a closed or overloaded API (401, 423) for ten
//     minutes, a rejected login (403) or a blocked version (426) for the session;
//   - failures are reported but never stored as results, so a game is tried again later;
//   - credentials go to curl on its standard input (never into its arguments or any log), and
//     nothing is sent without a certificate bundle to check the server against.
class ScreenScraperService {
public:
    enum class AccountState {
        Unknown,           // not checked yet
        Checking,
        Ok,
        NoDeveloperLogin,  // the settings file has no developer login
        NoUserLogin,       // no user name or password entered
        Rejected,          // ScreenScraper refused the user login
        DeveloperRejected, // ScreenScraper refused the developer login
        Unavailable,       // network or server problem; try again later
        Blocked,           // limits or a blocked version; not before restart
    };
    struct Account {
        AccountState state = AccountState::Unknown;
        std::string detail;   // plain words for the settings page
        int level = 0;
        int maxThreads = 0;
        long long requestsToday = 0;
        long long maxRequestsPerDay = 0;
        std::chrono::steady_clock::time_point checkedAt{};   // when the last check finished
    };

    enum class Phase {
        Idle,
        Scraping,     // asking ScreenScraper about the game
        Downloading,
        Verifying,
        Ready,        // the video file is on the card
        NotAvailable, // no such game or no video; the answer is stored
        Failed,       // could not finish; nothing stored; `message` says why
    };
    // What a refresh found for one kind of data.
    enum class Result { NotAsked, Pending, Found, NoMatch, Refused, AllowanceUsedUp, Unavailable };
    struct Snapshot {
        unsigned id = 0;            // changes with every request, so a screen can tell its own
        Phase phase = Phase::Idle;
        std::string videoPath;      // Ready (a video request)
        std::string imagePath;      // Ready (a box art request): the picture, at Request::outPath
        std::string imageRegion;    // its region as ScreenScraper names it ("eu", "wor", ...; also a refresh's cover)
        std::vector<std::string> regions;   // Ready (BoxartRegions): the regions that have a front cover ("eu", "us", ...), the best first
        int gameId = 0;             // Ready (BoxartRegions): ScreenScraper's id of the game, for BoxartMedia
        std::string title;          // the game's name as ScreenScraper knows it
        bool fromStore = false;     // NotAvailable: the answer was already stored
        std::string message;        // Failed
        // Refresh: what became of each kind of data; `shots` are the screenshot files downloaded.
        Result info = Result::NotAsked, video = Result::NotAsked, cover = Result::NotAsked, screenshots = Result::NotAsked;
        std::vector<std::string> shots;
        std::vector<SourceMatch> matches;   // Search
        Result search = Result::NotAsked;
    };

    // The user's reference of a game (docs/CURATION.md, U9, U17): which game of ScreenScraper it is, on which platform. gameId 0: none.
    struct Reference { int platformId = 0; long long gameId = 0; bool none = false; };   // none: "not at ScreenScraper"
    // What a game's stored answer is kept under: its title, or the id the user gave.
    static std::string storeKey(const std::string &titleKey, long long refGameId) { return refGameId > 0 ? "#" + std::to_string(refGameId) : titleKey; }

    struct Request {
        // BoxartRegions: finds the game like Boxart and lists the regions that have a front cover, downloads nothing (the picker asks one region
        // after the other with BoxartMedia, `gameId` and `mediaRegion`, so each picture is its own request at the service's pace).
        // Refresh: asks ScreenScraper again, whatever is stored, and fetches what is wanted: information (`wantInfo`, under `infoKey`), the video
        // (`wantVideo`), the front cover (to `outPath`, empty: not wanted) and screenshots (to `shotBase` + "1", "2"; empty: not wanted). A failure
        // or "not found" changes nothing that is stored. Only through requestKept().
        // Search: the games of `systemId` (0: every platform) whose name fits `searchTitle`, in Snapshot::matches. Only through requestKept().
        enum class Kind { Video, Boxart, BoxartRegions, BoxartMedia, Info, Refresh, Search };
        Kind kind = Kind::Video;
        // Info: the description and facts of the game, from the same search a video needs (so a video asked for afterwards finds the answer in the
        // cache). Written to the game info store under `infoKey` (gameScreenshotKey of the system and title), for a Video request too.
        std::string infoKey;
        // Boxart: the front cover of the game (type "box-2D"), written to `outPath`; nothing is stored in the cache (the box art run keeps its
        // own list of titles without a cover). Searched by title and system like a video; for Arcade by the ROM's zip name (`romName`, "sf2.zip")
        // with jeuInfos, because an .mra's name is not a game's title.
        std::string romName;
        int gameId = 0;             // BoxartMedia
        std::string mediaRegion;    // BoxartMedia
        std::string outPath;
        std::string shotBase;
        bool wantInfo = false, wantVideo = false;
        std::string systemKey;      // the GUI's key for the system, for the stored results
        int systemId = 0;           // ScreenScraper's system id
        std::string searchTitle;    // what to search for
        std::string titleKey;       // the comparison key of the title
        std::string region;         // "eu", "us" or "jp": preferred spelling of the title
        std::string pictureRegion;  // preferred region of box art and screenshots; empty: `region`
        bool onlyRegion = false;    // Boxart: only a cover of artRegion() (or World), else NotAvailable
        const std::string &artRegion() const { return pictureRegion.empty() ? region : pictureRegion; }
        long long storageLimitBytes = 0;   // 0 = no limit
        long long refGameId = 0;    // the user's: ask for this game, not by title or ROM name
        void use(const Reference &ref) {
            if (ref.gameId <= 0) return;
            refGameId = ref.gameId;
            systemId = ref.platformId;
        }
    };

    explicit ScreenScraperService(ScreenScraperCache &cache);
    ~ScreenScraperService();
    ScreenScraperService(const ScreenScraperService &) = delete;
    ScreenScraperService &operator=(const ScreenScraperService &) = delete;

    // Account. checkAccount() runs in the background; account() reads the latest state.
    void checkAccount();
    void forgetAccount();   // after the user changed the login: check again next time
    Account account() const;

    // Looks up the reference of a game's file; the host, which has the database, says how.
    void setReferenceLookup(std::function<Reference(const std::string &path)> lookup) { lookup_ = std::move(lookup); }
    Reference reference(const std::string &path) const { return lookup_ ? lookup_(path) : Reference(); }

    // A new request replaces and cancels the one in progress.
    void request(const Request &request);
    void cancel();
    Snapshot snapshot() const;

    // A request nothing replaces or cancels, with a snapshot of its own; the screens' requests wait until it is done. One at a time.
    void requestKept(const Request &request);
    Snapshot keptSnapshot() const;

    // Stored-result answers need no network, so a screen can ask at once.
    ScreenScraperCache &cache() { return cache_; }

private:
    using Params = std::vector<std::pair<std::string, std::string>>;

    void workerLoop();
    void runAccountCheck();
    void runRequest(const Request &request, unsigned id);
    void runBoxart(const Request &request, unsigned id);
    void runBoxartMedia(const Request &request, unsigned id);
    void runRefresh(const Request &request, unsigned id);
    void runSearch(const Request &request, unsigned id);
    // Asks for the game of a request (by the user's id, the ROM's name or the title). `match` points into `json`. NotAsked: cancelled.
    Result lookUp(const Request &request, unsigned id, JsonValue &json, const JsonValue *&match, std::string &message);
    // Downloads one picture of a game to `outPath`. NotAsked: cancelled.
    Result fetchPicture(const Request &request, unsigned id, long long gameId, const std::string &mediaName, const std::string &outPath, std::string &message);
    // The video of `result` on the card: there already, or downloaded and checked. NotAsked: cancelled.
    Result fetchVideo(const Request &request, unsigned id, const ScreenScraperResult &result, std::string &message);
    Result blockedResult() const;   // why no request may go out (worker only)
    void finish(unsigned id, Snapshot snapshot);
    void setPhase(unsigned id, Phase phase);
    bool gate(unsigned id, std::string &message);          // may a request go out now?
    void noteStatus(int status);                            // learn from an HTTP status
    void pause(std::chrono::milliseconds duration);         // cancel-aware wait
    bool cancelled(unsigned id) const;
    // One GET; returns the HTTP status, or 0 when the request could not be made or was cancelled.
    int get(const std::string &endpoint, const Params &params, const std::string &outPath,
            long long maxBytes, int timeoutSeconds, unsigned id);
    Params withLogin(const Params &params) const;

    ScreenScraperCache &cache_;
    std::function<Reference(const std::string &)> lookup_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    bool started_ = false;
    bool stopping_ = false;

    // Pending work (latest request wins).
    bool hasRequest_ = false;
    Request pending_;
    unsigned requestId_ = 0;
    static constexpr unsigned kKeptId = ~0u;   // never reached by requestId_
    bool hasKept_ = false;
    Request kept_;
    Snapshot keptSnapshot_;
    bool accountPending_ = false;

    ScreenScraperCredentials credentials_;   // read afresh at the start of each job
    Snapshot snapshot_;
    Account account_;
    std::atomic<unsigned> currentId_{0};
    std::atomic<bool> stop_{false};

    // Request rules; only the worker touches these.
    std::chrono::steady_clock::time_point lastRequest_{};
    std::chrono::steady_clock::time_point blockedUntil_{};
    std::atomic<bool> blockedForSession_{false};
    std::atomic<bool> loginBlocked_{false};   // the session block is a rejected login
    std::string blockReason_;                 // worker only
    Result blockResult_ = Result::Unavailable;   // worker only: what the session block means
};
