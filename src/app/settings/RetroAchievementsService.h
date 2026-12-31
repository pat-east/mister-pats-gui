#pragma once

// What the RetroAchievements category needs from the host. New in 0.9.1: there is no Classic counterpart (the Classic GUI
// stays frozen), so this interface is designed here, not ported. The host side is src/host/bridge/settings/
// AppRetroAchievementsSettings. Design notes: _vnext/RETROACHIEVEMENTS.md.
//
// The RA Main binary (odelot's Main_MiSTer fork, shipped as MiSTer_gui) reads /media/fat/retroachievements.cfg and needs
// a RetroAchievements *RA core* to read the game's memory. This service covers what the GUI does around that: the
// on/off switch, the account, and the cores. Nothing in it touches the running game.
//
// Everything slow (the sign-in, the core check, the core download) is a state machine the host steps in update(): the
// category polls the snapshots, nothing blocks, nothing retries by itself (AGENTS.md: a retry loop on the SD card or
// the network is a defect).

#include <cstdint>
#include "ui-framework/core/Image.h"
#include <string>
#include <vector>

namespace patsgui {

// The signed-in account as the GUI knows it. `signedIn` means: the user name and password are in the RA config file
// AND a sign-in with them succeeded (the answer is remembered, so the check needs no network at start).
struct RaAccount {
    bool signedIn = false;
    std::string user;
    long long score = -1;           // points (hardcore) of the last successful sign-in; -1 = not known
    long long softcoreScore = -1;   // points (softcore) of the last successful sign-in; -1 = not known
};

// The one sign-in attempt (user name + password -> RetroAchievements). One request, no retry.
struct RaLoginProgress {
    enum class State {
        Idle,          // nothing started
        Working,       // the request is out
        Done,          // accepted; the config file and the remembered account are written
        Rejected,      // RetroAchievements did not accept the user name or password (nothing was changed)
        Unavailable,   // no connection / no certificate bundle / RetroAchievements not reachable (nothing was changed)
        Failed         // the answer could not be read, or the config file could not be written
    };
    State state = State::Idle;
    std::string user;               // Done: the name as RetroAchievements spells it
    long long score = -1;
    long long softcoreScore = -1;
    std::string detail;             // Unavailable / Failed: the technical reason, one small line
};

// One RetroAchievements core (one system).
struct RaCoreEntry {
    enum class Status {
        Unknown,           // not checked yet in this session
        Missing,           // not installed
        UpToDate,          // installed and the newest release
        UpdateAvailable,   // installed, a newer release exists
        Failed             // the last install of this core failed
    };
    std::string name;               // "NES", "SNES", "MegaDrive": also the file name (<name>.rbf)
    Status status = Status::Unknown;
    std::string installedVersion;   // the release tag installed ("v1.6"), empty = none
    std::string latestVersion;      // the newest release tag, empty = not checked
    uint64_t bytes = 0;             // size of the newest .rbf (0 = unknown)
};

// What is installed, without asking the network (read from the host's own list of installed cores).
struct RaCoreSummary {
    int installed = 0;              // cores installed
    int total = 0;                  // cores RetroAchievements offers
    int outdated = 0;               // installed cores known to have a newer release (0 until a check ran)
};

// The core check and the install (one state machine: check, then install what the check found).
struct RaCoreProgress {
    enum class Phase {
        Idle,
        Checking,      // asks the release list of every core, one request per core
        Ready,         // the check finished: `cores` says what is missing or outdated
        Installing,    // downloads, verifies and installs the missing and outdated cores, one at a time
        Done,          // the install finished (see `failed`)
        Failed         // the check could not run or finished without an answer (see message/detail)
    };
    Phase phase = Phase::Idle;
    std::vector<RaCoreEntry> cores;   // all cores, in a fixed order
    int pending = 0;                  // missing + outdated cores found by the check
    uint64_t pendingBytes = 0;        // their download size
    int done = 0;                     // cores installed in this run
    int failed = 0;                   // cores that failed in this run
    float fraction = 0.0f;            // 0..1 over the whole run (check: cores asked, install: bytes)
    std::string current;              // the core being worked on ("NES")
    std::string message;              // Failed: what went wrong in plain words
    std::string detail;               // Failed / failed cores: the technical reason, one small line
};

// ---- The profile (Profile tab): what RetroAchievements says about the account, from the Web API (API_GetUserSummary), which needs the user's
// own Web API key (retroachievements.org, Settings, Keys; not the password). The host keeps the last answer on the card and asks again only
// when the page is opened and the answer is older than ten minutes, or when asked to (A on the page).
struct RaRecentGame {
    std::string title, console;
    std::string icon;                // image path for image(): "Images/001234.png" (empty = none)
    std::string lastPlayed;          // "29 Nov 2026" (the date part of what RA says; empty = not known)
    int earned = 0, total = 0;       // achievements earned / in the set
    long long gameId = 0;            // the RetroAchievements game id (0 = not known): the Profile tab asks the full set with it, whatever the system
};
struct RaRecentAchievement {
    std::string title, description, game;
    std::string badge;               // the badge name; its picture is image("Badge/<badge>.png")
    int points = 0;
    std::string when;                // "29 Nov 2026"
    bool hardcore = false;
};
struct RaProfile {
    enum class State {
        NeedsKey,   // no Web API key saved: nothing can be asked
        Idle,       // a key is saved, nothing loaded yet
        Loading,    // the request is out (`games` / `achievements` may hold the last answer)
        Ready,      // loaded
        Failed      // the last request failed (`games` / `achievements` may still hold the last good answer)
    };
    State state = State::NeedsKey;
    long long points = -1, softcore = -1;   // from the answer; -1 = not known
    long long rank = -1;                    // place in the hardcore ranking; -1 = not ranked or not known
    std::string userPic;                    // the profile picture, for image(): "UserPic/<name>.png" (empty = none)
    std::vector<RaRecentGame> games;                  // newest first
    std::vector<RaRecentAchievement> achievements;    // newest first
    std::string fetchedAt;                  // when the shown data was loaded ("29 Nov 22:41"); empty = never
    std::string message;                    // Failed: what went wrong in plain words
    std::string detail;                     // Failed: the technical reason, one small line
};

// ---- The achievements of one game (Game options -> Achievements): from the Web API, found by the ROM's hash. Only for systems whose hash rule the host
// knows (SNES, NES, Mega Drive, Game Boy / Color, GBA, Master System, Game Gear), only with RetroAchievements on, a Web API key and a signed-in account.
struct RaGameAchievement {
    std::string title, description;
    std::string badge;               // the badge name: image("Badge/<badge>.png"), or "Badge/<badge>_lock.png" while not achieved
    int points = 0;
    std::string earned;              // "29 Nov 2026" when achieved, else empty
    bool hardcore = false;
};
struct RaGameProgress {
    enum class Phase {
        Unsupported,   // nothing to show: RA off, no key, not signed in, or a system without a hash rule (the line is not shown)
        Working,       // hashing / asking (the line is not shown yet)
        Ready,         // known: `earned` of `total`
        NoSet,         // RetroAchievements has no achievements for this ROM (the line is not shown)
        Failed         // the lookup failed (the line is not shown; `message` says why for the log / a retry)
    };
    Phase phase = Phase::Unsupported;
    std::string title;               // the game's name at RetroAchievements
    int earned = 0, total = 0;
    int pointsEarned = 0, pointsTotal = 0;
    std::vector<RaGameAchievement> achieved;      // newest first
    std::vector<RaGameAchievement> notAchieved;   // fewest points first (the easy ones)
    std::string message, detail;
};

// Whether the MiSTer Main that runs on this device can track achievements. Only odelot's fork (the RA Main) can: it contains the path of
// retroachievements.cfg, which the plain Main does not. The host looks for that path in the RUNNING MiSTer_gui (/proc) and in the installed
// file, so "installed but not restarted" is told apart from "not installed".
struct RaProgram {
    enum class State {
        Unknown,         // not looked at yet (or looking)
        Ready,           // the running MiSTer Main can track achievements
        RestartNeeded,   // the installed MiSTer_gui can, the running one cannot: a restart brings it
        Missing          // neither can: the MiSTer Main has to be updated (Settings -> System -> MiSTer Main)
    };
    State state = State::Unknown;
};

class RetroAchievementsService {
public:
    virtual ~RetroAchievementsService() = default;
    virtual bool available() const = 0;

    // ---- The switch ("Use RetroAchievements"). A preference: with it on, the GUI starts games with the RA cores.
    virtual bool enabled() const = 0;
    virtual void setEnabled(bool on) = 0;

    // ---- Hardcore (retroachievements.cfg: hardcore=0|1). Off = softcore: cheats, save states and rewind are allowed and achievements count as softcore points. On = hardcore:
    // the RA Main switches cheats and save states off in the cores that can enforce it (NES, SNES, Mega Drive, N64, PSX, Master System, Game Boy, GBA, Virtual Boy) and the
    // achievements count as hardcore points. It applies from the next game start. False from setHardcore: the file could not be written (`error` says why; nothing changed).
    virtual bool hardcore() const = 0;
    virtual bool setHardcore(bool on, std::string &error) = 0;

    // ---- Account
    virtual RaAccount account() const = 0;
    // Sends user name and password to RetroAchievements (once). On success the host writes `username` and `password`
    // into the RA config file (keeping its other lines) and remembers the account. False: a sign-in is already running.
    // The password is never logged, never put on a command line and wiped after the call.
    virtual bool startLogin(const std::string &user, const std::string &password) = 0;
    virtual RaLoginProgress login() const = 0;
    virtual void cancelLogin() = 0;
    // Removes the user name and password from the RA config file and forgets the account. False: the file could not
    // be written; `error` says why (nothing was changed).
    virtual bool signOut(std::string &error) = 0;

    // ---- Cores
    virtual RaCoreSummary coreSummary() const = 0;
    virtual bool startCoreCheck() = 0;      // false: a check or install is already running
    virtual bool startCoreInstall() = 0;    // only after a check found something (phase Ready); false otherwise
    virtual void cancelCores() = 0;         // stops a check or an install; what is installed stays
    virtual RaCoreProgress cores() const = 0;

    // ---- The profile
    virtual bool hasApiKey() const = 0;
    // Saves the Web API key (empty removes it) in the host's own file, never in retroachievements.cfg and never in a log. False: not written.
    virtual bool saveApiKey(const std::string &key) = 0;
    virtual RaProfile profile() const = 0;
    // Loads the profile in the background. `force` asks even when the saved answer is fresh. Cheap to call: it does nothing without a key,
    // while a request is out, or while the saved answer is younger than ten minutes (unless forced).
    virtual void refreshProfile(bool force) = 0;

    // ---- Pictures from RetroAchievements: a badge ("Badge/12345.png", "Badge/12345_lock.png") or a game icon ("Images/001234.png"). Returns null until the picture
    // is on the card and decoded; the first call for a path queues the download (one at a time, kept on the card for good, never retried after a failure in this session).
    // Cheap to call every frame.
    virtual ui::ImagePtr image(const std::string &path) = 0;

    // ---- One game. `romPath` is the file the way MiSTer names it (a zip as "<zip>/<inner>"), `core` the system's core path ("_Console/SNES").
    // Cheap to call every frame: the answer is kept in memory; the first call starts hashing and asking in the background (one request at a time).
    virtual RaGameProgress gameProgress(const std::string &romPath, const std::string &core) = 0;
    // The same for a RetroAchievements game id (a game of the Profile tab's list): no ROM, no hash rule, so every system works. Same rules: cheap to
    // call every frame, the first call asks in the background, the answer is kept in memory and asked again after ten minutes.
    virtual RaGameProgress gameProgressById(long long gameId) = 0;
    // A set gameProgress() already knows is asked again (the API's "refresh").
    virtual void refreshGame(const std::string &romPath) { (void)romPath; }
    // Asks the network for the set of this game again even when the saved one is fresh (Refresh on the Profile page). What is shown stays until the
    // new answer is there. Does nothing for a game that was not asked for before, or while a request for it is out.
    virtual void refreshGameById(long long gameId) { (void)gameId; }
    // What is in memory for this game, Ready or nothing (a default RaGameProgress): no network, no disk, cheap to call every frame.
    virtual RaGameProgress peekGameById(long long gameId) { (void)gameId; return RaGameProgress(); }
    // Reads the saved sets of these games from the card into memory in the background (no network, nothing for a game without a saved set), so that
    // moving the focus over them shows the set at once. Cheap to call again with the same ids.
    virtual void preloadGameSets(const std::vector<long long> &gameIds) { (void)gameIds; }

    // ---- The MiSTer Main
    virtual RaProgram program() const = 0;
    virtual void refreshProgram() = 0;      // looks again in the background (reads the two files once); cheap to call

    // The host steps its state machines here, once per frame while the Settings tab is shown. Cheap when idle.
    virtual void update(float deltaSeconds) = 0;
};

}  // namespace patsgui
