#include "attract/AttractRunner.h"

#include <algorithm>

namespace attract {

const char *const kMenuCore = "/media/fat/menu.rbf";

Runner::Runner(const Queue &queue, const std::string &workDir, unsigned seed, Env &env)
    : queue_(queue), workDir_(workDir), env_(env), random_(seed) {}

long long Runner::gameTimeMs() const {
    return (long long)std::max(queue_.gameTimeSec, kMinGameTimeSec) * 1000LL;
}

void Runner::start() {
    if (queue_.entries.empty()) { outcome_ = Outcome::NothingToPlay; return; }
    // The GUI shuffled the queue; start at its beginning. When the GUI has already started the first game (it does, so that it ends
    // exactly as it does for any launch), this one is taken as loaded now.
    position_ = 0;
    if (queue_.firstLoaded) {
        current_ = 0;
        position_ = 1;
        haveCurrent_ = true;
        loadedAt_ = env_.nowMs();
        loading_ = true;
        sawCore_ = false;
        return;
    }
    loadNext();
}

void Runner::shuffleForNextRound() {
    std::shuffle(queue_.entries.begin(), queue_.entries.end(), random_);
    position_ = 0;
}

void Runner::loadNext() {
    // Up to the queue's length in attempts: an entry whose command cannot even be sent is skipped, not retried.
    for (size_t attempts = 0; attempts < queue_.entries.size() + 1; ++attempts) {
        if (position_ >= queue_.entries.size()) {
            const std::string last = haveCurrent_ ? queue_.entries[current_ % queue_.entries.size()].value : std::string();
            shuffleForNextRound();
            if (queue_.entries.size() > 1 && !last.empty() && queue_.entries[0].value == last)
                std::swap(queue_.entries[0], queue_.entries[1]);
        }
        current_ = position_++;
        const Entry &entry = queue_.entries[current_];

        std::string target;
        if (entry.kind == Entry::Kind::Mra) {
            target = entry.value;
        } else {
            target = workDir_ + "/current.mgl";
            if (!env_.writeFile(target, entry.value)) { env_.log("cannot write " + target); continue; }
        }
        env_.log("load " + entry.system + ": " + entry.name);
        const long long now = env_.nowMs();
        if (!env_.loadCore(target)) {
            env_.log("the command could not be sent");
            if (++strikes_ >= kMaxStrikes) { finish(Outcome::Failed, false); return; }
            continue;
        }
        haveCurrent_ = true;
        loadedAt_ = now;
        loading_ = true;
        sawCore_ = false;
        return;
    }
    finish(Outcome::Failed, false);
}

void Runner::onAction(Action action) {
    if (finished() || action == Action::None || !haveCurrent_) return;
    const long long since = env_.nowMs() - loadedAt_;
    if (since < kSettleMs) return;   // what a load itself stirs up
    switch (action) {
        case Action::Play: keep(); finish(Outcome::Play, false); break;
        case Action::Menu: keep(); finish(Outcome::Menu, false); break;
        case Action::Back: finish(Outcome::Back, true); break;
        case Action::Next:
            if (since >= kNextMinMs) loadNext();
            break;
        case Action::None: break;
    }
}

void Runner::tick() {
    if (finished() || !haveCurrent_) return;
    const long long now = env_.nowMs();
    const std::string core = env_.coreName();
    const bool menu = core == "MENU";

    if (loading_) {
        if (!core.empty() && !menu) sawCore_ = true;
        if (sawCore_ && menu) { finish(Outcome::MenuReturned, false); return; }   // the player left (OSD -> Reboot)
        if (now - loadedAt_ >= kLoadWindowMs) {
            loading_ = false;
            if (!sawCore_ && menu) {
                // Nothing started: the menu core is still showing.
                env_.log("the game did not start");
                if (++strikes_ >= kMaxStrikes) { finish(Outcome::Failed, false); return; }
                loadNext();
                return;
            }
            strikes_ = 0;
        }
        return;
    }
    if (menu) { finish(Outcome::MenuReturned, false); return; }
    if (now - loadedAt_ >= gameTimeMs()) loadNext();
}

void Runner::keep() {
    // The player keeps this game: hand it to the GUI for its history (a file in RAM; the helper never writes to the SD card).
    if (!haveCurrent_) return;
    const Entry &entry = queue_.entries[current_];
    env_.writeFile(workDir_ + "/played", entry.name + "\t" + entry.system + "\t" + entry.path + "\n");
}

void Runner::stop(Outcome why) {
    if (!finished()) finish(why, false);
}

void Runner::finish(Outcome why, bool loadMenu) {
    outcome_ = why;
    env_.log(std::string("end: outcome ") + std::to_string(int(why)));
    if (loadMenu) env_.loadCore(kMenuCore);
}

}  // namespace attract
