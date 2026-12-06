#pragma once

// The attract mode's sequence of games, without any I/O of its own: time, the MiSTer's command FIFO, /tmp/CORENAME and file writes come
// through `Env`, so the rules (docs: _vnext/ATTRACT-MODE.md) can be tested on a host. Lean helper: standard library only.

#include <random>
#include <string>

#include "attract/AttractInput.h"
#include "attract/AttractQueue.h"

namespace attract {

class Env {
public:
    virtual ~Env() = default;
    virtual long long nowMs() = 0;
    virtual bool loadCore(const std::string &path) = 0;       // `load_core <path>` to the MiSTer's command FIFO
    virtual std::string coreName() = 0;                       // the content of /tmp/CORENAME, trimmed ("" when unreadable)
    virtual bool writeFile(const std::string &path, const std::string &content) = 0;   // RAM only (/tmp/mister-attract)
    virtual void log(const std::string &line) = 0;
};

enum class Outcome {
    Running,
    Play,           // Start or A: the game stays, the helper ends
    Menu,           // the main menu button: the OSD opens, the game stays, the helper ends
    Back,           // another button or a direction: the menu core was loaded, the GUI starts again
    MenuReturned,   // the menu core is back without our doing (OSD -> Reboot): the helper ends
    Failed,         // three launches in a row did not start: the menu core was loaded
    NothingToPlay,  // the queue has no entries
    Stopped,        // SIGTERM or the queue file was removed
};

constexpr long long kSettleMs = 2000;       // input right after a load is ignored (a load can cause events)
constexpr long long kNextMinMs = 8000;      // Select is not taken sooner than this after a load (SD card, TV re-sync)
constexpr long long kLoadWindowMs = 15000;  // a started game must show up as a core within this time
constexpr int kMaxStrikes = 3;
extern const char *const kMenuCore;         // "/media/fat/menu.rbf"

class Runner {
public:
    Runner(const Queue &queue, const std::string &workDir, unsigned seed, Env &env);

    void start();                              // loads the first game
    void onAction(Action action);              // one classified input event
    void tick();                               // call about once a second
    void stop(Outcome why);                    // from a signal or a removed queue

    bool finished() const { return outcome_ != Outcome::Running; }
    Outcome outcome() const { return outcome_; }
    int strikes() const { return strikes_; }
    size_t current() const { return current_; }

private:
    void loadNext();
    void finish(Outcome why, bool loadMenu);
    void keep();
    void shuffleForNextRound();
    long long gameTimeMs() const;

    Queue queue_;
    std::string workDir_;
    Env &env_;
    std::mt19937 random_;

    Outcome outcome_ = Outcome::Running;
    size_t current_ = 0;
    size_t position_ = 0;              // next entry to take
    bool haveCurrent_ = false;
    long long loadedAt_ = 0;
    bool loading_ = false;             // inside the load window
    bool sawCore_ = false;
    int strikes_ = 0;
};

}  // namespace attract
