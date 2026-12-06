#include "attract/AttractMain.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>

#include "attract/AttractInput.h"
#include "attract/AttractQueue.h"
#include "attract/AttractRunner.h"

namespace attract {
namespace {

// The numbers in AttractInput.h are copies, so the host tests build anywhere; here they are checked against the kernel's header.
static_assert(code::kEvKey == EV_KEY && code::kEvAbs == EV_ABS && code::kEvSyn == EV_SYN && code::kEvRel == EV_REL, "event types");
static_assert(code::kSynDropped == SYN_DROPPED, "SYN_DROPPED");
static_assert(code::kBtnSouth == BTN_SOUTH && code::kBtnEast == BTN_EAST && code::kBtnNorth == BTN_NORTH && code::kBtnWest == BTN_WEST, "face");
static_assert(code::kBtnTl == BTN_TL && code::kBtnTr == BTN_TR && code::kBtnSelect == BTN_SELECT && code::kBtnStart == BTN_START, "pad");
static_assert(code::kBtnMode == BTN_MODE && code::kBtnMouse == BTN_MOUSE && code::kBtnTrigger == BTN_TRIGGER, "pad 2");
static_assert(code::kKeyEnter == KEY_ENTER && code::kKeyTab == KEY_TAB && code::kKeySpace == KEY_SPACE && code::kKeyF12 == KEY_F12, "keys");
static_assert(code::kKeyKpEnter == KEY_KPENTER && code::kKeyMenu == KEY_MENU && code::kKeySelect == KEY_SELECT, "keys 2");
static_assert(code::kAbsX == ABS_X && code::kAbsRz == ABS_RZ && code::kAbsGas == ABS_GAS && code::kAbsBrake == ABS_BRAKE, "axes");
static_assert(code::kAbsHat0X == ABS_HAT0X && code::kAbsHat3Y == ABS_HAT3Y, "hats");

constexpr long long kStartDelayMs = 1500;     // the GUI is still handing back the input devices and the console
constexpr long long kRescanMs = 5000;         // wireless pads come back as new nodes
constexpr size_t kLogLimit = 32 * 1024;
const char *const kCommandFifo = "/dev/MiSTer_cmd";
const char *const kCoreNameFile = "/tmp/CORENAME";

volatile sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }

long long monotonicMs() {
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000LL + now.tv_nsec / 1000000LL;
}

class RealEnv : public Env {
public:
    explicit RealEnv(const std::string &workDir) : workDir_(workDir) {}

    long long nowMs() override { return monotonicMs(); }

    bool loadCore(const std::string &path) override {
        // Non-blocking: when the MiSTer program is not reading, the open fails instead of hanging for good.
        const int fd = open(kCommandFifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return false;
        const std::string command = "load_core " + path + "\n";
        const ssize_t written = write(fd, command.data(), command.size());
        close(fd);
        return written == ssize_t(command.size());
    }

    std::string coreName() override {
        const int fd = open(kCoreNameFile, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return std::string();
        char buffer[64];
        const ssize_t got = read(fd, buffer, sizeof(buffer) - 1);
        close(fd);
        if (got <= 0) return std::string();
        std::string name(buffer, size_t(got));
        while (!name.empty() && (name.back() == '\n' || name.back() == '\r' || name.back() == ' ' || name.back() == '\0')) name.pop_back();
        return name;
    }

    bool writeFile(const std::string &path, const std::string &content) override {
        const std::string temporary = path + ".new";
        FILE *file = std::fopen(temporary.c_str(), "w");
        if (!file) return false;
        const bool written = std::fwrite(content.data(), 1, content.size(), file) == content.size();
        const bool closed = std::fclose(file) == 0;
        if (!written || !closed || std::rename(temporary.c_str(), path.c_str()) != 0) { std::remove(temporary.c_str()); return false; }
        return true;
    }

    void log(const std::string &line) override {
        if (logged_ > kLogLimit) return;
        FILE *file = std::fopen((workDir_ + "/log").c_str(), "a");
        if (!file) return;
        const std::string text = std::to_string(monotonicMs() / 1000) + "s " + line + "\n";
        std::fwrite(text.data(), 1, text.size(), file);
        std::fclose(file);
        logged_ += text.size();
    }

private:
    std::string workDir_;
    size_t logged_ = 0;
};

bool testBit(const unsigned long *bits, int bit) {
    const size_t perWord = 8 * sizeof(unsigned long);
    return (bits[size_t(bit) / perWord] >> (size_t(bit) % perWord)) & 1;
}

constexpr int kPollMs = 50;                  // how often the devices' state is looked at (a tap of 100 ms is seen, a 20 ms blip may not be)
constexpr int kKeyWords = (KEY_MAX / (8 * sizeof(unsigned long))) + 1;
constexpr int kAbsSlots = ABS_HAT3Y + 1;

// All input devices, looked at by STATE and not by events. While a core runs, the MiSTer program grabs every input device exclusively
// (EVIOCGRAB, `grabbed` in its input.cpp), so reading events gives nothing (measured on a device: 0 bytes while the buttons were
// pressed). The kernel keeps the state of the keys and axes of a grabbed device up to date, and EVIOCGKEY / EVIOCGABS still answer:
// two ioctls per device every 50 ms, from memory, nothing from the SD card.
class Pads {
public:
    explicit Pads(bool confirmOnRight) : confirmOnRight_(confirmOnRight) {}
    ~Pads() { for (auto &entry : pads_) close(entry.second.fd); }

    void rescan() {
        DIR *dir = opendir("/dev/input");
        if (!dir) return;
        std::vector<std::string> seen;
        while (dirent *entry = readdir(dir)) {
            if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
            const std::string path = std::string("/dev/input/") + entry->d_name;
            seen.push_back(path);
            if (pads_.count(path)) continue;
            openPad(path);
        }
        closedir(dir);
        for (auto it = pads_.begin(); it != pads_.end();) {
            if (std::find(seen.begin(), seen.end(), it->first) == seen.end()) { close(it->second.fd); it = pads_.erase(it); }
            else ++it;
        }
    }

    size_t count() const { return pads_.size(); }

    // One look at every device: the actions that the changes since the last look mean.
    std::vector<Action> look() {
        std::vector<Action> actions;
        std::vector<std::string> gone;
        for (auto &entry : pads_) {
            if (!lookAt(entry.second, actions)) gone.push_back(entry.first);
        }
        for (const std::string &path : gone) {
            auto found = pads_.find(path);
            if (found != pads_.end()) { close(found->second.fd); pads_.erase(found); }
        }
        return actions;
    }

private:
    struct Pad {
        int fd = -1;
        bool generic = false;
        std::unique_ptr<DeviceClassifier> classifier;
        unsigned long keys[kKeyWords] = {};
        int abs[kAbsSlots] = {};
        bool hasAbs[kAbsSlots] = {};
    };

    // The axes worth watching: sticks, triggers and the hats.
    static bool watchedAxis(int axis) {
        return axis <= ABS_RZ || axis == ABS_GAS || axis == ABS_BRAKE || (axis >= ABS_HAT0X && axis <= ABS_HAT3Y);
    }

    void openPad(const std::string &path) {
        const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return;
        unsigned long types[(EV_MAX / (8 * sizeof(unsigned long))) + 1] = {};
        if (ioctl(fd, EVIOCGBIT(0, sizeof(types)), types) < 0 || (!testBit(types, EV_KEY) && !testBit(types, EV_ABS))) { close(fd); return; }
        unsigned long caps[kKeyWords] = {};
        bool generic = false;
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(caps)), caps) >= 0)
            generic = testBit(caps, BTN_TRIGGER) && !testBit(caps, BTN_SOUTH) && !testBit(caps, BTN_EAST);

        Pad pad;
        pad.fd = fd;
        pad.generic = generic;
        pad.classifier.reset(new DeviceClassifier(generic, confirmOnRight_));
        // What is down now does not count until it was let go once; the first look afterwards sees no change.
        if (ioctl(fd, EVIOCGKEY(sizeof(pad.keys)), pad.keys) >= 0)
            for (int key = 0; key <= KEY_MAX; ++key)
                if (testBit(pad.keys, key)) pad.classifier->markKeyHeld(key);
        unsigned long absBits[(ABS_MAX / (8 * sizeof(unsigned long))) + 1] = {};
        if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) >= 0) {
            for (int axis = 0; axis < kAbsSlots; ++axis) {
                if (!watchedAxis(axis) || !testBit(absBits, axis)) continue;
                input_absinfo info{};
                if (ioctl(fd, EVIOCGABS(axis), &info) < 0) continue;
                pad.abs[axis] = info.value;
                pad.hasAbs[axis] = true;
                if (axis >= ABS_HAT0X) pad.classifier->abs(axis, info.value);          // a hat held now waits for a release
                else pad.classifier->addAxis(axis, info.minimum, info.maximum, info.value);
            }
        }
        pads_[path] = std::move(pad);
    }

    // False when the device is gone.
    bool lookAt(Pad &pad, std::vector<Action> &actions) {
        unsigned long now[kKeyWords] = {};
        if (ioctl(pad.fd, EVIOCGKEY(sizeof(now)), now) < 0) return errno != ENODEV;
        if (std::memcmp(now, pad.keys, sizeof(now)) != 0) {
            for (int key = 0; key <= KEY_MAX; ++key) {
                const bool was = testBit(pad.keys, key), is = testBit(now, key);
                if (was == is) continue;
                const Action action = pad.classifier->key(key, is ? 1 : 0);
                if (action != Action::None) actions.push_back(action);
            }
            std::memcpy(pad.keys, now, sizeof(now));
        }
        for (int axis = 0; axis < kAbsSlots; ++axis) {
            if (!pad.hasAbs[axis]) continue;
            input_absinfo info{};
            if (ioctl(pad.fd, EVIOCGABS(axis), &info) < 0) { if (errno == ENODEV) return false; continue; }
            if (info.value == pad.abs[axis]) continue;
            pad.abs[axis] = info.value;
            const Action action = pad.classifier->abs(axis, info.value);
            if (action != Action::None) actions.push_back(action);
        }
        return true;
    }

    bool confirmOnRight_;
    std::map<std::string, Pad> pads_;
};

const char *actionName(Action action) {
    switch (action) {
        case Action::Play: return "play";
        case Action::Next: return "next";
        case Action::Back: return "back";
        case Action::Menu: return "menu";
        case Action::None: break;
    }
    return "none";
}

bool belowTmp(const std::string &path) { return path.compare(0, 5, "/tmp/") == 0 && path.find("..") == std::string::npos; }

}  // namespace

int attractMain(int argc, char **argv) noexcept {
    std::string queuePath = std::string(kWorkDir) + "/" + kQueueName;
    if (argc >= 3) queuePath = argv[2];
    if (!belowTmp(queuePath)) return 64;
    const size_t slash = queuePath.rfind('/');
    const std::string workDir = queuePath.substr(0, slash);

    // No terminal, no output: the GUI's console and its stderr file are not ours.
    const int null = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); if (null > 2) close(null); }
    std::signal(SIGHUP, SIG_IGN);
    std::signal(SIGPIPE, SIG_IGN);
    struct sigaction action {};
    action.sa_handler = onSignal;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);

    // One helper at a time. The lock goes away with the process, whatever way it ends.
    const int lockFd = open((workDir + "/lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lockFd < 0 || flock(lockFd, LOCK_EX | LOCK_NB) != 0) return 0;
    {
        const std::string pid = std::to_string(getpid()) + "\n";
        if (ftruncate(lockFd, 0) == 0) { const ssize_t ignored = write(lockFd, pid.data(), pid.size()); (void)ignored; }
    }

    Queue queue;
    if (!readQueueFile(queuePath, queue)) return 2;
    RealEnv env(workDir);
    Pads pads(queue.confirmOnRight);
    pads.rescan();
    env.log("start: " + std::to_string(queue.entries.size()) + " games, " + std::to_string(pads.count()) + " input devices");

    // Give the GUI a moment to let go of the devices and the console before the first game is loaded.
    const long long begin = monotonicMs();
    while (monotonicMs() - begin < kStartDelayMs && !g_stop) { pads.look(); ::poll(nullptr, 0, kPollMs); }   // (a press now waits for its release)

    Runner runner(queue, workDir, unsigned(monotonicMs()) ^ unsigned(getpid()), env);
    if (!g_stop) runner.start();
    long long lastTick = monotonicMs(), lastScan = lastTick;
    while (!runner.finished()) {
        if (g_stop) { runner.stop(Outcome::Stopped); break; }
        for (Action next : pads.look()) { env.log(std::string("input: ") + actionName(next)); runner.onAction(next); }
        ::poll(nullptr, 0, kPollMs);
        const long long now = monotonicMs();
        if (now - lastScan >= kRescanMs) { pads.rescan(); lastScan = now; }
        if (now - lastTick >= 1000) {
            lastTick = now;
            struct stat info {};
            if (stat(queuePath.c_str(), &info) != 0) { runner.stop(Outcome::Stopped); break; }   // the GUI removed the queue
            runner.tick();
        }
    }
    return 0;
}

}  // namespace attract
