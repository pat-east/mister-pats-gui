#pragma once

// The new GUI's view of the games library: one pure-virtual interface, plain value types, no threads.
//
// Rules (see src/app/README.md):
//   - Everything is called on the GUI thread. Implementations do their slow work (decoding, scanning,
//     searching) in small steps inside update(); no call here may block for a visible time.
//   - Art never blocks: a picture that is not loaded yet comes back as {nullptr, loading=true}; ask again
//     on a later frame (revision() changes when something arrived).
//   - Ids are opaque strings. Never parse them.

#include <cstdint>
#include <string>
#include <vector>

#include "app/settings/RetroAchievementsService.h"
#include "ui-framework/core/Image.h"

namespace patsgui {

using SystemId = std::string;   // stable per system; also the key of a system's hidden flag

// A game is addressed by its system and its id (unique inside the system).
struct GameRef {
    SystemId system;
    std::string id;
    bool empty() const { return id.empty(); }
};

// Art sizes. Each is a maximum box in design pixels at 1080p; the picture keeps its proportions and is
// never enlarged. They match the Classic GUI's prepared variants.
enum class ArtSize { Small, Grid, Home, Detail };
struct ArtBounds { int width, height; };
// The compact display (CRT.md prototype): the standard grid cover is the small one (128), and cells are not scaled with the height.
inline bool &compactDisplay() { static bool on = false; return on; }
// The first region of the settings' order ("eu", "us", "jp"): what the systems are called (SystemNames.h). Set by the host.
inline std::string &systemRegion() { static std::string region = "us"; return region; }
// The size of a tab icon in the compact display, in pixels: 16 on a 480 line screen, larger on a 240 line one (set by the host).
inline int &compactTabIconPx() { static int px = 16; return px; }
inline ArtBounds artBounds(ArtSize size) {
    if (compactDisplay() && size == ArtSize::Grid) size = ArtSize::Small;
    switch (size) {
        case ArtSize::Small:  return {128, 128};
        case ArtSize::Grid:   return {245, 245};
        case ArtSize::Home:   return {178, 178};
        case ArtSize::Detail: return {689, 624};
    }
    return {245, 245};
}

// A picture slot. image is set once loaded; loading is true while it may still arrive. Both empty
// means "there is no art": draw the placeholder and do not ask again soon.
struct Art {
    ui::ImagePtr image;
    bool loading = false;
};

// ---- Game playlists
constexpr const char *kFavoritesList = "favorites";   // the built-in lists' ids (Favorites: favorites.txt, Recently played: the history)
constexpr const char *kRecentList = "recent";
struct PlaylistInfo {
    std::string id, name, icon;   // icon: a Bootstrap icon name
    bool builtIn = false;         // Favorites and Recently played: cannot be renamed, deleted or given another icon
    int count = 0;                // the games the list shows now
};
enum class PlaylistResult { Ok, Empty, TooLong, Exists, Reserved, BadIcon, NotFound, Duplicate, WriteFailed };

struct SystemInfo {
    SystemId id;
    std::string name;        // display name
    std::string group;       // "Consoles", "Computers", ... (may be empty)
    int gameCount = -1;      // -1 while not known yet
    bool hidden = false;
    bool isArcade = false;
    // ---- Systems tab additions (defaults keep other tabs and implementations unchanged)
    int order = 0;           // position in the Classic catalog (grouped order); equal values keep name order
    bool noCore = false;     // no core is installed for it: the tile says so (Classic "no core")
};

// ---- Settings -> Cores -> System to core association (additive; the defaults mean "nothing to show")
struct SystemCore {
    SystemId id;             // the system's key (not its display name)
    std::string name;        // display name
    std::string core;        // the core it plays with, "GBA (DB9)"; empty: no core is associated
    std::string version;     // the date of that core's newest build, "2026-10-24"; empty when none
    bool chosen = false;     // the user chose it (false: the automatic core)
};
struct CoreChoice {
    std::string id;          // empty: Automatic
    std::string core;        // for Automatic: the core it would play with, empty when none was found
    std::string version;
    std::string group;       // "Consoles", "Computers", ...
    bool current = false;
};

struct GameInfo {
    GameRef ref;
    std::string title;
    std::string systemName;  // display name of its system
    bool favorite = false;
    int versionCount = 1;    // > 1: several ROM versions share this title

    // Metadata from the arcade check (the .mra files and what the drives hold for them). Empty / false
    // for a game the check has not seen; `checked` says whether it has. Cheap: no detail() call needed
    // to fill a table row.
    std::string year, manufacturer, category;
    bool checked = false;     // the arcade check knows this game
    bool works = false;       // "might work": core found, ROM zip found and its CRCs match
    bool coreFound = false;
    bool romFound = false;
    bool romCrcOk = false;
};

// Which games a list shows by the arcade check: everything, the ones that might work, or the checked ones
// that do not. A game the check has not seen counts as neither Working nor Broken.
enum class Works { All, Working, Broken };

// A ROM version that carries an MSU-1 patch (SNES games with extra audio): its file name has "MSU1", "MSU-1" or "MSU 1". The versions with it are preferred
// over the others wherever a version is chosen for the user: preselected in the Game options and started when a game is started without a choice.
inline bool isMsuVersion(const std::string &pathOrLabel) {
    std::string lower;
    for (char c : pathOrLabel) lower += char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    size_t at = lower.find("msu");
    while (at != std::string::npos) {
        size_t next = at + 3;
        if (next < lower.size() && (lower[next] == '-' || lower[next] == ' ' || lower[next] == '_')) ++next;
        if (next < lower.size() && lower[next] == '1') return true;
        at = lower.find("msu", at + 1);
    }
    return false;
}

struct GameVersion {
    std::string id;
    std::string label;       // e.g. "Europe"; may be empty (for an arcade game with a core date: "<group> · Core <date>")
    std::string group;       // the label without the core date: versions of one group differ in their core only
    std::string coreDate;    // an arcade version's core date ("2026-11-19"); empty = none or not arcade
    long long sizeBytes = 0; // the ROM file's size (a zip: the archive's); 0 = not known (a folder, or the file could not be read)
};

struct GameDetail {
    GameInfo info;
    std::string file;        // file name of the representative ROM
    std::vector<GameVersion> versions;   // empty when there is only one
    bool discBased = false;              // a disc system (PlayStation, Saturn, ...): the versions are the game's discs ("Disc 1", "Disc 2")
    bool floppyBased = false;            // a computer game whose versions are all disk images ("Disk 1", "Side B"): the versions are its floppies
    // Metadata that exists today. Empty strings are unknown; nothing is invented.
    std::string year, players, rating, overview;
    // rating: the average of 1 to 5 stars from LaunchBox ("4.69"), only with enough votes behind it; ratingVotes: how many ("1036").
    std::string ratingVotes;
    // From libretro and LaunchBox (Settings -> Game data -> Game info), for the systems they cover. Empty = unknown.
    std::string developer, publisher, genre;
    std::string coreFile;    // the core file the arcade check resolved (e.g. an .rbf); empty = none found
    std::string romFile;     // the ROM zip(s) the game wants, as named by its .mra
    // manufacturer, category and the check flags are in info.
};

// ---- Game info filters (Games tab). The facts come from the libretro database and LaunchBox (the rating from LaunchBox only); a game without them never matches a filter.
enum class FilterField { Genre, Players, Decade, Developer, Publisher, Rating };
struct GameFilter {
    std::string genre, players, decade, developer, publisher, rating;   // empty = any. players: "1", "2+", "3+", "4+"; decade: "1990s"; rating: "3+", "4+" (stars)
    bool active() const { return !genre.empty() || !players.empty() || !decade.empty() || !developer.empty() || !publisher.empty() || !rating.empty(); }
    bool operator==(const GameFilter &o) const {
        return genre == o.genre && players == o.players && decade == o.decade && developer == o.developer && publisher == o.publisher &&
               rating == o.rating;
    }
    bool operator!=(const GameFilter &o) const { return !(*this == o); }
    std::string &field(FilterField f) {
        switch (f) {
            case FilterField::Genre: return genre;
            case FilterField::Players: return players;
            case FilterField::Decade: return decade;
            case FilterField::Developer: return developer;
            case FilterField::Publisher: return publisher;
            case FilterField::Rating: return rating;
        }
        return genre;
    }
    const std::string &field(FilterField f) const { return const_cast<GameFilter *>(this)->field(f); }
};
// One value a filter can take, with the number of games that have it (data, not a key).
struct FilterChoice {
    std::string value;
    int games = 0;
};

// A folder the user sorted a system's games into (the folder row of the Games tab).
struct GameFolder {
    std::string key;     // names it to the library
    std::string label;   // what is shown; empty: the games directly in the system's folder
    int games = 0;
    bool hidden = false; // the user took it out of the row; its games are still among all games
};

// The arcade check: a walk over the drives' .mra files. It never runs on its own (it touches the drives);
// the Arcade tab starts it when the user asks.
struct ArcadeScanState {
    enum class Phase { Idle, Running, Done };
    Phase phase = Phase::Idle;
    float progress = 0.0f;   // 0..1; 0 while still finding files
    int total = 0;           // files to check (0 until known)
    int checked = 0;         // files looked at so far (Classic's "Checking Arcade game n of m")
    int working = 0;         // "might work" so far, counted over the entries (Classic's header and progress)
    int entries = 0;         // .mra files that were read so far (the m of Classic's "n of m might work")
};

enum class LaunchStatus { Started, NeedsVersion, Failed };
struct LaunchResult {
    LaunchStatus status = LaunchStatus::Failed;
    std::string error;       // plain words, for a dialog; empty unless Failed
};

struct SearchState {
    std::string query;
    bool done = true;                // false while the implementation is still working through games
    std::vector<GameInfo> results;   // so far: the first kMaxSearchResults matches in title order
    bool more = false;               // matches beyond those exist (shown as "500+"); false while all matches so far fit
    static constexpr int kMaxSearchResults = 500;
};

// ---- Games tab value types (additive)
// Screenshots of one game, looked up online only for the game whose Game options are open.
struct ScreenshotState {
    enum class Phase { Idle, Searching, Ready, Missing };
    Phase phase = Phase::Idle;
    int count = 0;           // screenshots available (Ready)
};
// A different box art for a game (Game options -> Set different box art). The sources the user has set up are asked for the game's covers; every
// cover found is one candidate, with the source it came from. Polled like the screenshots: the search runs while the picker is open.
struct BoxartCandidate {
    std::string id;       // opaque; given back to chooseBoxart()
    std::string source;   // "libretro", "TheGamesDB", "ScreenScraper" (data)
    std::string note;     // what tells it apart from the others, e.g. a region ("Europe"); may be empty (data)
};
struct BoxartSourceResult {
    std::string name;      // "libretro", "TheGamesDB", "ScreenScraper" (data)
    bool done = false;     // this source has answered
    int found = 0;         // covers it gave
    std::string problem;   // why it gave none, in plain words (data); empty when it simply had none
};
struct BoxartSearch {
    enum class Phase { Idle, Searching, Ready, Failed };
    Phase phase = Phase::Idle;                 // Searching: some sources have not answered yet (candidates found so far are listed)
    std::vector<BoxartCandidate> candidates;
    std::vector<BoxartSourceResult> sources;   // the sources that are asked, and what each one gave
    std::string error;                         // Failed: why, in plain words (data)
};
enum class BoxartSave { Idle, Saving, Done, Failed };
// The video preview of the game a list view or Game options shows. Everything is optional: with the
// feature off, `status` is empty and nothing plays.
struct PreviewState {
    std::string status;      // the one line under the picture ("Looking for a video...", ...); data, not a key
    bool playing = false;    // a video is playing: draw previewFrame() in place of the box art
};

// Read-only snapshot of the optical drive and the disc in it.
struct DiscStatus {
    enum class Media { NoDrive, NoDisc, Checking, Readable, Unsupported, Unreadable };
    enum class Console { Unknown, PlayStation, Saturn };
    enum class ArtState { Idle, Searching, Ready, Missing };
    Media media = Media::NoDrive;
    Console console = Console::Unknown;
    std::string device, model;
    std::string title, identifier, region;   // as read from the disc
    std::string error;                       // technical reason for Unreadable (secondary line)
    bool coreReady = false;                  // the core and package needed for this disc are installed
    bool packageBusy = false;                // the package is being updated
    bool launching = false;                  // a launch is under way (re-check before start)
    ArtState artState = ArtState::Idle;
    std::string year, players, rating, coop, overview;
    int screenshotCount = 0;
    bool canStart() const { return media == Media::Readable && coreReady && !packageBusy && !launching && !backupBusy; }
    uint64_t generation = 0;                 // changes when another disc is seen
    // ---- Disc tab additions (defaults keep other code compiling)
    // What is missing when coreReady is false: the FPGA core file for this console, or the scoped
    // Physical Disc package (main, MGL, config). None when ready or when it does not matter.
    enum class Blocker { None, CoreMissing, PackageMissing };
    Blocker blocker = Blocker::None;
    // The core and package are ready but no MGL path is known for this console: Classic's Start button looks ready and A says
    // "The Physical Disc MGL is unavailable." The tab answers A with that text in a dialog.
    bool mglMissing = false;
    // A disc backup is running: the drive is in use, so Start and a fresh check wait.
    bool backupBusy = false;
    // For the API (discPeek): the name of this disc's artwork on the card (empty: none for it) and whether a lookup for it runs now.
    std::string artworkId;
    bool artworkSearching = false;
};

// ---- Backup disc (Disc tab): copies the user's own PlayStation or Saturn disc to a USB device as cue/bin.
struct BackupTarget {
    std::string id;           // what startBackup() takes ("/media/usb0")
    std::string name;         // "usb0"
    uint64_t freeBytes = 0, totalBytes = 0;
};

struct DiscBackupPlan {
    bool available = false;           // a readable PlayStation or Saturn disc, and no backup running
    std::string name;                 // the folder (and file) name the backup will have
    std::string existing;             // a backup of this disc is already here (its path); empty = none
    std::vector<BackupTarget> targets;   // mounted, writable USB devices; empty = none connected
};

struct DiscBackupState {
    enum class Phase { Idle, Running, Done, Cancelled, Failed, Finishing };   // Finishing: the finished backup is being added to the library
    enum class Failure { None, Exists, NoSpace, Unreadable, Write, Drive };
    Phase phase = Phase::Idle;
    Failure failure = Failure::None;
    std::string name, target, path;   // the backup's name, the USB device, the finished folder
    std::string detail;               // the technical sentence for the Details line
    uint64_t doneBytes = 0, totalBytes = 0;
    int secondsLeft = -1;             // -1 = not known yet
    double bytesPerSecond = 0.0;
    bool listed = false;              // Done: the game is in the library's list of its system already
    uint32_t verified = 0;            // data sectors checked against their EDC
    int64_t badSector = -1;
    uint64_t neededBytes = 0, freeBytes = 0;   // Failure::NoSpace
};

class Library {
public:
    virtual ~Library() = default;

    // Call once per frame before drawing. Does bounded work and may change revision().
    virtual void update(float deltaSeconds) = 0;
    // Changes whenever something the GUI shows may have changed (art arrived, favorites, systems,
    // search progress, disc state). The host redraws when it differs from the value it last drew.
    virtual uint64_t revision() const = 0;
    // Re-reads favorites, recents, hidden flags and the system list (called when the GUI opens).
    virtual void refresh() = 0;
    // False for the sample implementation: the tabs may show a "sample data" note.
    virtual bool isSample() const { return false; }

    // ---- systems
    // Hidden systems are included with hidden=true so a settings tab can show them; the Systems tab
    // filters. Systems without games are not listed. Sorted by display name.
    virtual std::vector<SystemInfo> systems() = 0;
    // ---- Systems tab: the "Show Arcade in Consoles" preference. When true the Systems tab also lists
    // arcade systems (hidden flags still apply). Default false.
    virtual bool showArcadeInSystems() { return false; }
    // ---- Systems tab: the systems that need a BIOS file the check did not find (a required file that is missing, the wrong size or unreadable).
    // Empty until the check has run. Cheap: called every frame. Default none.
    virtual std::vector<SystemId> systemsMissingBios() { return std::vector<SystemId>(); }
    virtual void setSystemHidden(const SystemId &system, bool hidden) = 0;
    virtual Art systemArt(const SystemId &system, ArtSize size) = 0;
    // The pictures the first screens need (the console icons of the Systems tab) are in memory: the splash screen waits for this, so the tab
    // shows them at once. A library that has nothing to load is always ready.
    virtual bool ready() { return true; }

    // ---- games of a system (window access; the title order is alphabetical and stable).
    // An EMPTY system id means all systems: every game of every system, sorted by title across systems
    // (the Games tab's "all games" list). `filter` narrows by the arcade check (see Works).
    virtual int gameCount(const SystemId &system, Works filter = Works::All) = 0;
    virtual std::vector<GameInfo> games(const SystemId &system, int offset, int count,
                                        Works filter = Works::All) = 0;
    // Index of the first game of the previous (-1) or next (+1) first letter after `fromIndex`
    // ("0-9" counts as one letter); `fromIndex` itself when there is none.
    virtual int jumpLetter(const SystemId &system, int fromIndex, int direction,
                           Works filter = Works::All) = 0;
    virtual Art gameArt(const GameRef &game, ArtSize size, bool priority = false) = 0;
    // The cover of the Game options panel. Classic's Game options ignore Settings > Interface > "Show box art" (App::
    // openGameActions requests the cover itself), while the tiles and the list's detail panel honor it: an implementation
    // gates gameArt() with the setting and leaves this call free. Default: gameArt().
    virtual Art gameOptionsArt(const GameRef &game, ArtSize size, bool priority = false) { return gameArt(game, size, priority); }
    // The cover sized to a given box (real pixels), for a detail panel: Classic requests the cover at the size of the
    // panel's picture slot (GamesScreen::renderDetail), so the picture fills the slot whatever the screen and text
    // size. Gated by "Show box art" like gameArt(). Default: the large fixed size.
    // `large`: on the compact displays too, the large prepared cover scaled to the box (the Sliding view's focused cover), not the small one that is never enlarged.
    virtual Art gameArtFit(const GameRef &game, int width, int height, bool priority = false, bool large = false) {
        (void)width; (void)height; (void)large;
        return gameArt(game, ArtSize::Detail, priority);
    }
    // The game's own background picture (its "-BG" file), loaded at the given size, for the faint backdrop of a detail panel.
    // Empty when the game has none or "Show box art" is off. Asked for the focused game only.
    virtual Art gameBackground(const GameRef &game, int width, int height) { (void)game; (void)width; (void)height; return Art(); }

    // ---- favorites and recents (small lists, returned whole; recents newest first)
    virtual std::vector<GameInfo> favorites() = 0;
    // Home's favorites strip. Classic's Home and its Favorites tab build their lists by different rules (a favorite whose file
    // is gone is shown by Home and not by the tab), so an implementation may answer differently; the default is favorites().
    virtual std::vector<GameInfo> homeFavorites() { return favorites(); }
    virtual std::vector<GameInfo> recents() = 0;
    // Returns the new state.
    virtual bool toggleFavorite(const GameRef &game) = 0;
    virtual void removeRecent(const GameRef &game) = 0;

    // ---- Core per system (Settings -> Cores -> System to core association)
    virtual std::vector<SystemCore> systemCores() { return {}; }
    virtual std::vector<CoreChoice> coreChoices(const SystemId &system) { (void)system; return {}; }
    virtual bool chooseCore(const SystemId &system, const std::string &choiceId) { (void)system; (void)choiceId; return false; }   // empty id: Automatic

    // ---- Game playlists (docs: _vnext/vnext.md, "Game playlists"; additive, the defaults mean "no playlists")
    // Two built-in lists, Favorites (id kFavoritesList) and Recently played (kRecentList), come first; then the user's lists by name.
    // Ids are opaque except for those two. All calls are cheap (lists are in memory); a list's games are built once per change.
    virtual std::vector<PlaylistInfo> playlists() { return {}; }
    virtual bool hasUserPlaylists() { return false; }
    // The games of a list as the Favorites tab shows them (Favorites and user lists: by title; Recently played: newest first).
    virtual std::vector<GameInfo> playlistGames(const std::string &list) { (void)list; return {}; }
    // The ids of the lists (Favorites and user lists, never Recently played) that hold this game, any of its versions counted.
    virtual std::vector<std::string> playlistsWithGame(const GameRef &game) { (void)game; return {}; }
    // Adding stores the game's file; removing drops every version. Favorites and Recently played answer like their own calls
    // (toggleFavorite, removeRecent); a built-in list refuses add for Recently played with Reserved.
    virtual PlaylistResult addToPlaylist(const GameRef &game, const std::string &list) { (void)game; (void)list; return PlaylistResult::NotFound; }
    virtual PlaylistResult removeFromPlaylist(const GameRef &game, const std::string &list) { (void)game; (void)list; return PlaylistResult::NotFound; }
    // Name rules (trimmed, 1-32 characters, unique, not a built-in name). ignoreList: the list being renamed. `clean` gets the trimmed name.
    virtual PlaylistResult checkPlaylistName(const std::string &name, std::string &clean, const std::string &ignoreList = std::string()) {
        (void)name; (void)ignoreList; clean.clear(); return PlaylistResult::NotFound;
    }
    virtual PlaylistResult createPlaylist(const std::string &name, const std::string &icon, std::string &idOut) {
        (void)name; (void)icon; idOut.clear(); return PlaylistResult::NotFound;
    }
    virtual PlaylistResult renamePlaylist(const std::string &list, const std::string &name) { (void)list; (void)name; return PlaylistResult::NotFound; }
    virtual PlaylistResult setPlaylistIcon(const std::string &list, const std::string &icon) { (void)list; (void)icon; return PlaylistResult::NotFound; }
    virtual PlaylistResult deletePlaylist(const std::string &list) { (void)list; return PlaylistResult::NotFound; }

    // ---- Favorites tab (additive; defaults keep other implementations compiling)
    // The view the Favorites tab shows when it opens (0 Grid, 1 Grid-Small, 2 Grid-List) and the call that
    // remembers the user's choice. Whether it is remembered at all is the implementation's rule.
    virtual int favoritesView() { return 0; }
    virtual void setFavoritesView(int view) { (void)view; }

    // ---- Home tab (additive): the view of the search results, remembered like the others (0 Grid, 1 Small, 2 List).
    virtual int homeView() { return 0; }
    virtual void setHomeView(int view) { (void)view; }
    // True when Settings > Default view is "Individual" (each screen remembers its own view). Classic's Home names the view
    // button in its help only then (HomeScreen::hints); with a global default the view is the setting's and Y is not offered.
    virtual bool viewsIndividual() { return true; }

    // ---- Arcade tab (additive): the view its list opens with (0 Grid, 1 Small, 2 List). Classic (App::init, cycleDefaultView):
    // the global Game view, and Grid when the setting is Individual (the Arcade list has no view of its own to remember).
    virtual int arcadeView() { return 0; }

    // ---- Games tab (additive; defaults keep other tabs and implementations unchanged)
    // The view the Games tab opens with (0 Grid, 1 Grid-Small, 2 Grid-List) for all games or for one system,
    // and the call that remembers the user's choice. Whether it is remembered is the implementation's rule.
    virtual int gamesView(bool oneSystem) { (void)oneSystem; return 0; }
    virtual void setGamesView(bool oneSystem, int view) { (void)oneSystem; (void)view; }
    // Screenshots of one game (Game options). The online lookup starts on the first call for a game.
    // ---- A different box art for one game. The row in Game options is shown when this is true (some source besides the local files is usable).
    virtual bool canChooseBoxart(const GameRef &game) { (void)game; return false; }
    // Starts asking the sources (replaces an earlier search); the answer is polled with boxartSearch(). endBoxartSearch() stops it.
    virtual void startBoxartSearch(const GameRef &game) { (void)game; }
    virtual BoxartSearch boxartSearch() { return BoxartSearch(); }
    virtual void endBoxartSearch() {}
    // The cover of a candidate (ArtSize::Grid); loading while it is on its way.
    virtual Art boxartCandidateArt(const std::string &id) { (void)id; return Art(); }
    // Downloads the chosen cover, scales and saves it as the game's box art; revision() changes when it is done and the game shows it.
    virtual void chooseBoxart(const GameRef &game, const std::string &id) { (void)game; (void)id; }
    virtual BoxartSave boxartSave() { return BoxartSave::Idle; }
    virtual ScreenshotState gameScreenshots(const GameRef &game) { (void)game; return ScreenshotState(); }
    // Settings > Interface > "Show screenshots in game options": the strip of screenshots in the panel. The lookup still runs (it also brings the description).
    virtual bool showGameScreenshots() const { return true; }
    // The RetroAchievements of a game (0.9.1): found by the ROM's hash and asked at RetroAchievements, only for the game whose Game options are
    // open. `versionId` is the chosen ROM version (empty: the game's own). Phase Unsupported (the default) means there is nothing to show.
    virtual RaGameProgress gameAchievements(const GameRef &game, const std::string &versionId) { (void)game; (void)versionId; return RaGameProgress(); }
    // A RetroAchievements picture (a badge or a game icon, see RetroAchievementsService::image): null until it is there.
    virtual ui::ImagePtr achievementImage(const std::string &path) { (void)path; return ui::ImagePtr(); }
    virtual Art gameScreenshot(const GameRef &game, int index, ArtSize size, bool priority = false) {
        (void)game; (void)index; (void)size; (void)priority; return Art();
    }
    // The video preview. focusPreview() is called every frame while a view shows the game (and nothing
    // else is open over it); a frame without the call stops the preview. The slot is the size of the
    // picture area: a video larger than that is not played and never scaled.
    virtual void focusPreview(const GameRef &game, int slotWidth, int slotHeight) {
        (void)game; (void)slotWidth; (void)slotHeight;
    }
    virtual PreviewState preview() { return PreviewState(); }
    virtual ui::ImagePtr previewFrame() { return ui::ImagePtr(); }
    // Changes for every new video frame that previewFrame() holds, and ONLY for that: a new frame does not
    // change revision(). The host then redraws just the video (TabView::redrawPreview) instead of the whole
    // screen. Everything else about the preview (status text, playing or not) still changes revision().
    virtual uint64_t previewFrameSerial() const { return 0; }

    // ---- search. setSearch() starts (or replaces) a search; the answer fills in through searchState().
    // An empty system id searches every visible system. A search belongs to its caller (`owner`, any number a
    // caller picks for itself; src/app/SearchHeader gives each header its own): two callers never replace each
    // other's search or read each other's answer. An empty query ends the caller's search and frees it.
    // The calls without an owner are one shared slot (owner 0), kept for implementations and callers that
    // do not need more.
    virtual void setSearch(const std::string &query, const SystemId &scope) = 0;
    virtual SearchState searchState() = 0;
    virtual void setSearch(const std::string &query, const SystemId &scope, int owner) {
        (void)owner; setSearch(query, scope);
    }
    virtual SearchState searchState(int owner) { (void)owner; return searchState(); }
    // The search rule, for a list the tab holds itself (the favorites): does a game match the query? The same
    // rule as the searches above (Classic's: every word of the query starts a word of the title or the system).
    virtual bool matchesSearch(const std::string &title, const std::string &systemName, const std::string &query) {
        return title.find(query) != std::string::npos || systemName.find(query) != std::string::npos;
    }

    // ---- Game info (0.9.4). True when game facts are on the card (Settings -> Game data -> Game info was run).
    virtual bool gameInfoAvailable() { return false; }
    // The values a filter offers, in the field's own order: genre and developer/publisher by name, players and decade
    // natural. Each value comes with the number of games of `scope` (empty: every game) that the OTHER filters let by and that
    // have it, i.e. what the list would hold after choosing it. Empty without game info.
    virtual std::vector<FilterChoice> filterChoices(FilterField field, const SystemId &scope = SystemId()) { (void)field; (void)scope; return {}; }
    // The filter the game lists apply (gameCount(), games(), jumpLetter() of a system or of all games). Only the Games tab
    // sets it, and clears it when it is left, so no other list is ever narrowed by it. Changes revision().
    virtual GameFilter gameFilter() { return GameFilter(); }
    virtual void setGameFilter(const GameFilter &filter) { (void)filter; }

    // ---- Folders. The folders of a system's games, those directly in the system's folder first; empty when there is nothing to choose.
    virtual std::vector<GameFolder> gameFolders(const SystemId &system) { (void)system; return {}; }
    // Narrows the lists of this one system (gameCount(), games(), jumpLetter(), filterChoices()) to a folder; an empty key: all its games.
    // As with the filter, only the Games tab sets it and clears it when it is left, and a search ignores it. Changes revision().
    virtual void setGameFolder(const SystemId &system, const std::string &key) { (void)system; (void)key; }
    // The folder the user chose last for a system, kept over a restart. Remembering the same one again costs nothing.
    virtual std::string rememberedFolder(const SystemId &system) { (void)system; return std::string(); }
    virtual void rememberFolder(const SystemId &system, const std::string &key) { (void)system; (void)key; }
    // Takes a folder out of the row or puts it back (GameFolder::hidden); kept over a restart.
    virtual void setFolderHidden(const SystemId &system, const std::string &key, bool hidden) { (void)system; (void)key; (void)hidden; }

    // ---- one game
    virtual GameDetail detail(const GameRef &game) = 0;
    // Starts the game. versionId may be empty; with several versions and no recent choice the result
    // is NeedsVersion and the tab asks the user, then calls again with the chosen version.
    // True once a game or a disc was started and the host is handing the screen to the core (after launch() answered
    // Started, or startDisc() got through). The shell plays the launch sound from it when it owns the sounds.
    virtual bool standingDown() const { return false; }
    virtual LaunchResult launch(const GameRef &game, const std::string &versionId = std::string()) = 0;

    // ---- arcade check
    virtual ArcadeScanState arcadeScan() = 0;
    // Starts (or restarts) the check; progress shows in arcadeScan(), results fill GameInfo/GameDetail.
    virtual void startArcadeScan() = 0;
    // ---- additions of the Arcade tab (defaults keep other implementations compiling)
    // Stops a running check at the user's request (Classic: B on the status screen cancels the scan).
    // arcadeScan() then reports Idle; a later startArcadeScan() starts over.
    virtual void cancelArcadeScan() {}
    // The check's verdicts for the API: the .mra paths that might work and those that do not. False while the check has not finished (none ran, or one is running).
    virtual bool arcadeVerdicts(std::vector<std::string> &working, std::vector<std::string> &broken) { (void)working; (void)broken; return false; }

    // ---- disc
    virtual DiscStatus disc() = 0;
    // The same without watching the disc for the Disc tab: no artwork lookup starts (the API reads the drive with it).
    virtual DiscStatus discPeek() { return disc(); }
    virtual Art discArt(ArtSize size) = 0;
    virtual Art discScreenshot(int index, ArtSize size) = 0;
    // Starts the inserted disc after a fresh re-check (takes a few frames; disc().launching is true).
    virtual void startDisc() = 0;
    // Asks the drive for a fresh look and, if wanted, fetches the artwork again.
    virtual void rescanDisc() = 0;
    virtual void reloadDiscArt() = 0;
    // Whether the Disc tab is in the tab row (Classic: a drive is present and the Disc package is installed and set
    // up). The shell asks every frame, so answer from memory. When it turns false while the tab is active, the shell
    // returns to Home.
    virtual bool discTabAvailable() { return true; }
    // ---- Disc tab addition: abandons a start that is still re-checking (the Classic screen does this
    // when the user leaves the tab). Default: nothing to cancel.
    virtual void cancelDiscLaunch() {}
    // ---- Backup disc (defaults: not available)
    virtual DiscBackupPlan backupPlan() { return DiscBackupPlan(); }
    // Starts the copy to the USB device `targetId` (one of the plan's targets). False when it cannot start.
    virtual bool startBackup(const std::string &targetId) { (void)targetId; return false; }
    virtual DiscBackupState backupState() { return DiscBackupState(); }
    virtual void cancelBackup() {}
    // The user has seen the outcome (Done, Cancelled, Failed): back to Idle.
    virtual void clearBackup() {}
};

}  // namespace patsgui
