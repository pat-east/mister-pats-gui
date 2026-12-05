#pragma once

// What Settings -> Library -> Extra games needs from the host (concept: _vnext/EXTRA-CORES.md, mockups: _vnext/mockups/extra-cores/).
// Extra games are games that the official updates do not include; each is one entry (a game), and a core is installed with the first game
// that needs it. The host (src/host/bridge/settings/AppExtraGamesSettings) implements this on top of src/device/ExtraCore*; the host
// runner of the app uses SampleExtraGamesService. Every call is cheap and never blocks: long work is a state the host advances and the
// page polls. available() == false: the row does nothing.

#include <cstdint>
#include <string>
#include <vector>

namespace patsgui {

// One file an install would write (or would not, when it is already there).
struct ExtraGameFile {
    std::string name;        // "Arcade-KillerInstinct_20261119.rbf"
    std::string folder;      // "_Extra/cores"
    uint64_t bytes = 0;
    bool core = false;       // the core the game runs on (shared with other games), not the game's own file
    bool present = false;    // already there, identical: nothing is written
};

struct ExtraGame {
    enum class Install {
        NotInstalled,     // the game's files are not there
        Installed,        // installed by this GUI, as pinned
        UpdateAvailable,  // installed by this GUI, an older version than the tested one
        Damaged,          // installed by this GUI, and a file was changed or removed since
        Found,            // the files are there and are the tested ones, but this GUI did not install them (can be taken over)
        Different,        // files are there and are not the tested ones: another version, or the user's own
    };
    std::string id;                 // the catalog id ("killer-instinct-2")
    std::string title, year, maker, summary;
    Install install = Install::NotInstalled;

    // What a play needs (the same checks as the Arcade game status).
    bool romFound = false, crcOk = false;
    bool diskNeeded = false, diskFound = false, chdFound = false;
    bool ready = false;             // everything is in place: it can be played
    std::string romTarget;          // "games/mame/kinst.zip": where the ROM set goes, with its name
    std::string diskTarget;         // "games/kinst/kinst.img": where the raw image goes, with its name; empty: none needed
    std::string diskHint;           // plain words: what the image is and how it is made
    std::string status;             // the Status column: the first thing that is missing, with its folder, or "Ready"

    // Details.
    std::string coreVersion;        // the pinned core version ("20261119")
    std::string installedVersion;   // the version recorded at install; empty: none
    std::string license;            // empty: none stated upstream (the page says "No license stated")
    std::string source, requirement, tested;
    std::vector<std::string> notes;
    std::vector<std::string> conflicts;        // Different: the files in the way
    std::vector<ExtraGameFile> files;          // what an install writes, and what is already there
    std::string coreSharedWith;     // the title of another installed game that uses the same core; empty: none
};

// The state of an install or a removal that runs.
struct ExtraGamesWork {
    enum class Task { None, Install, Remove };
    enum class State { Idle, Working, Done, Failed, Cancelled, Refused };
    enum class Phase { Checking, Downloading, Verifying, Installing };
    Task task = Task::None;
    State state = State::Idle;
    std::string gameId;
    Phase phase = Phase::Checking;
    uint64_t fileIndex = 0, fileCount = 0;
    uint64_t bytes = 0, totalBytes = 0;
    std::string message;                       // the installer's own words (the Details line of an error)
    std::vector<std::string> conflicts, kept, shared;
    bool busy() const { return state == State::Working; }
};

class ExtraGamesService {
public:
    virtual ~ExtraGamesService() = default;
    virtual bool available() const = 0;
    // Once per frame while the Settings tab is shown (poll, advance a state machine).
    virtual void update(float deltaSeconds) = 0;

    // The games of the catalog, with the state of each. Cheap: the host keeps the result of its last inspection.
    virtual std::vector<ExtraGame> games() const = 0;
    // True while an inspection of the card runs (the list says "Checking").
    virtual bool checking() const = 0;
    // Looks at the card again (files, ROM sets, disk images): the page calls it when it opens and on "Check again".
    virtual void refresh() = 0;

    // Install or update `id` (the core comes with it when it is missing). Files that are already there and are the tested ones are taken
    // over without a download (Install::Found). `replace`: files that were not installed by this GUI may be replaced (the old ones are
    // kept). False: refused (another task runs, unknown id).
    virtual bool startInstall(const std::string &id, bool replace) = 0;
    virtual bool startRemove(const std::string &id) = 0;
    virtual void cancel() = 0;
    virtual ExtraGamesWork work() const = 0;

    // Starts the game (the GUI leaves, MiSTer's loader takes over). False: it could not be started, `error` says why in plain words.
    virtual bool play(const std::string &id, std::string &error) = 0;
};

}  // namespace patsgui
