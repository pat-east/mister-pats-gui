#include "Storage.h"
#include "api/KeyInput.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <fstream>
#include <map>
#include <string>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

// Key presses through a virtual keyboard (uinput). The device exists only while keys are sent: it is created, given time to be noticed (Main watches
// /dev/input and opens new devices at once), used and removed, so no extra keyboard stays on the MiSTer between two calls.

namespace api {
namespace {

void pauseMs(int ms) {
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&t, nullptr);
}

class UinputKeys {
public:
    ~UinputKeys() { close(); }

    bool open(std::string &error) {
        fd_ = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0) { error = std::string("/dev/uinput: ") + std::strerror(errno); return false; }
        bool ok = ioctl(fd_, UI_SET_EVBIT, EV_KEY) >= 0 && ioctl(fd_, UI_SET_EVBIT, EV_SYN) >= 0;
        for (int code = 1; ok && code < 128; ++code) ok = ioctl(fd_, UI_SET_KEYBIT, code) >= 0;
        struct uinput_user_dev dev;
        std::memset(&dev, 0, sizeof dev);
        std::snprintf(dev.name, UINPUT_MAX_NAME_SIZE, "MiSTer Pat API keyboard");
        dev.id.bustype = BUS_VIRTUAL;
        dev.id.vendor = 0x1209;
        dev.id.product = 0x0001;
        dev.id.version = 1;
        if (!ok || write(fd_, &dev, sizeof dev) != ssize_t(sizeof dev) || ioctl(fd_, UI_DEV_CREATE) < 0) {
            error = std::string("the virtual keyboard could not be created: ") + std::strerror(errno);
            close();
            return false;
        }
        created_ = true;
        return true;
    }

    bool key(int code, int value) { return emit(EV_KEY, code, value) && emit(EV_SYN, SYN_REPORT, 0); }

    void close() {
        if (fd_ >= 0) {
            if (created_) ioctl(fd_, UI_DEV_DESTROY);
            ::close(fd_);
        }
        fd_ = -1;
        created_ = false;
    }

private:
    bool emit(int type, int code, int value) {
        struct input_event e;
        std::memset(&e, 0, sizeof e);
        e.type = static_cast<__u16>(type);
        e.code = static_cast<__u16>(code);
        e.value = value;
        return write(fd_, &e, sizeof e) == ssize_t(sizeof e);
    }

    int fd_ = -1;
    bool created_ = false;
};

bool testBit(const unsigned char *bits, size_t size, int bit) { return bit >= 0 && size_t(bit / 8) < size && (bits[bit / 8] >> (bit % 8)) & 1; }

// What the real controller reports, read from its event device (a read-only open; works while the GUI has it grabbed).
struct PadCaps {
    struct input_id id;
    unsigned char keys[96];
    unsigned char abs[8];
    struct input_absinfo info[64];
    bool ok = false;

    explicit PadCaps(const std::string &node) {
        std::memset(&id, 0, sizeof id);
        std::memset(keys, 0, sizeof keys);
        std::memset(abs, 0, sizeof abs);
        std::memset(info, 0, sizeof info);
        const int fd = ::open(("/dev/input/" + node).c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return;
        ok = ioctl(fd, EVIOCGID, &id) >= 0;
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs);
        for (int a = 0; a < 64; ++a)
            if (testBit(abs, sizeof abs, a)) ioctl(fd, EVIOCGABS(a), &info[a]);
        ::close(fd);
    }
    bool hasKey(int code) const { return testBit(keys, sizeof keys, code); }
    bool hasAbs(int code) const { return code >= 0 && code < 64 && testBit(abs, sizeof abs, code); }
};

// Which of our button names this pad can press.
std::vector<std::string> buttonsOf(const PadCaps &caps) {
    std::vector<std::string> names;
    for (const PadButton &b : padButtons()) {
        if (b.code > 0) { if (caps.hasKey(b.code)) names.push_back(b.name); continue; }
        const bool hat = caps.hasAbs(ABS_HAT0X) && caps.hasAbs(ABS_HAT0Y);
        const bool keys = caps.hasKey(0x220) && caps.hasKey(0x221) && caps.hasKey(0x222) && caps.hasKey(0x223);
        const bool stick = caps.hasAbs(ABS_X) && caps.hasAbs(ABS_Y);
        if (hat || keys || stick) names.push_back(b.name);
    }
    return names;
}

// A copy of the controller with the same name, ids, buttons and axes.
class UinputPad {
public:
    ~UinputPad() { close(); }

    bool open(const PadInfo &pad, const PadCaps &caps, std::string &error) {
        fd_ = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0) { error = std::string("/dev/uinput: ") + std::strerror(errno); return false; }
        caps_ = &caps;
        bool ok = ioctl(fd_, UI_SET_EVBIT, EV_KEY) >= 0 && ioctl(fd_, UI_SET_EVBIT, EV_SYN) >= 0;
        for (int code = 0x100; ok && code < 0x300; ++code)
            if (caps.hasKey(code)) ok = ioctl(fd_, UI_SET_KEYBIT, code) >= 0;
        struct uinput_user_dev dev;
        std::memset(&dev, 0, sizeof dev);
        std::snprintf(dev.name, UINPUT_MAX_NAME_SIZE, "%s", pad.name.c_str());
        dev.id = caps.id;
        bool anyAbs = false;
        for (int a = 0; a < 64; ++a) anyAbs = anyAbs || caps.hasAbs(a);
        if (anyAbs && ok) ok = ioctl(fd_, UI_SET_EVBIT, EV_ABS) >= 0;
        for (int a = 0; ok && a < 64; ++a) {
            if (!caps.hasAbs(a)) continue;
            ok = ioctl(fd_, UI_SET_ABSBIT, a) >= 0;
            dev.absmin[a] = caps.info[a].minimum;
            dev.absmax[a] = caps.info[a].maximum;
            dev.absfuzz[a] = caps.info[a].fuzz;
            dev.absflat[a] = caps.info[a].flat;
        }
        if (!ok || write(fd_, &dev, sizeof dev) != ssize_t(sizeof dev) || ioctl(fd_, UI_DEV_CREATE) < 0) {
            error = std::string("the virtual controller could not be created: ") + std::strerror(errno);
            close();
            return false;
        }
        created_ = true;
        return true;
    }

    // One code of a stroke goes down (value 1) or up (0): a button, or a direction through the hat, the D-pad keys or the stick.
    bool set(int code, int value) {
        if (code > 0) return emit(EV_KEY, code, value) && sync();
        const bool hat = caps_->hasAbs(ABS_HAT0X) && caps_->hasAbs(ABS_HAT0Y);
        const bool keys = caps_->hasKey(0x220) && caps_->hasKey(0x221) && caps_->hasKey(0x222) && caps_->hasKey(0x223);
        const bool horizontal = code == kPadLeft || code == kPadRight;
        const int sign = (code == kPadUp || code == kPadLeft) ? -1 : 1;
        if (hat) return emit(EV_ABS, horizontal ? ABS_HAT0X : ABS_HAT0Y, value ? sign : 0) && sync();
        if (keys) return emit(EV_KEY, code == kPadUp ? 0x220 : code == kPadDown ? 0x221 : code == kPadLeft ? 0x222 : 0x223, value) && sync();
        const int axis = horizontal ? ABS_X : ABS_Y;
        const struct input_absinfo &i = caps_->info[axis];
        const int middle = (i.minimum + i.maximum) / 2;
        return emit(EV_ABS, axis, value ? (sign < 0 ? i.minimum : i.maximum) : middle) && sync();
    }

    void close() {
        if (fd_ >= 0) {
            if (created_) ioctl(fd_, UI_DEV_DESTROY);
            ::close(fd_);
        }
        fd_ = -1;
        created_ = false;
    }

private:
    bool sync() { return emit(EV_SYN, SYN_REPORT, 0); }
    bool emit(int type, int code, int value) {
        struct input_event e;
        std::memset(&e, 0, sizeof e);
        e.type = static_cast<__u16>(type);
        e.code = static_cast<__u16>(code);
        e.value = value;
        return write(fd_, &e, sizeof e) == ssize_t(sizeof e);
    }

    int fd_ = -1;
    bool created_ = false;
    const PadCaps *caps_ = nullptr;
};

class DeviceKeys : public KeyInput {
public:
    bool available() override { return access("/dev/uinput", W_OK) == 0; }

    // The joysticks the kernel lists (/proc/bus/input/devices: a block per device with its ids, name and handlers; "js" is a joystick).
    std::vector<PadInfo> pads() override {
        std::vector<PadInfo> out;
        std::map<std::string, int> seen;
        std::ifstream in("/proc/bus/input/devices");
        std::string line;
        PadInfo pad;
        bool joystick = false;
        auto finish = [&] {
            if (joystick && !pad.name.empty() && pad.name != "MiSTer virtual input") {
                char key[32];
                std::snprintf(key, sizeof key, "%04x-%04x", pad.vendor, pad.product);
                char id[48];
                std::snprintf(id, sizeof id, "pad-%s-%d", key, seen[key]++);
                pad.id = id;
                if (!pad.node.empty()) pad.buttons = buttonsOf(PadCaps(pad.node));
                out.push_back(pad);
            }
            pad = PadInfo();
            joystick = false;
        };
        while (std::getline(in, line)) {
            if (line.empty()) { finish(); continue; }
            if (line.compare(0, 3, "I: ") == 0) {
                const size_t v = line.find("Vendor="), p = line.find("Product=");
                if (v != std::string::npos) pad.vendor = int(std::strtol(line.c_str() + v + 7, nullptr, 16));
                if (p != std::string::npos) pad.product = int(std::strtol(line.c_str() + p + 8, nullptr, 16));
            } else if (line.compare(0, 9, "N: Name=\"") == 0) {
                pad.name = line.substr(9, line.size() - 10);
            } else if (line.compare(0, 3, "H: ") == 0) {
                const size_t h = line.find(" js");
                joystick = h != std::string::npos || line.find("=js") != std::string::npos;
                const size_t e = line.find("event");
                if (e != std::string::npos) {
                    size_t end = e;
                    while (end < line.size() && line[end] != ' ') ++end;
                    pad.node = line.substr(e, end - e);
                }
            }
        }
        finish();
        return out;
    }

    bool sendPad(const PadInfo &pad, const std::vector<KeyStroke> &strokes, std::string &error) override {
        if (pad.node.empty()) { error = "the controller has no event device"; return false; }
        const PadCaps caps(pad.node);
        if (!caps.ok) { error = "the controller could not be read"; return false; }
        UinputPad copy;
        if (!copy.open(pad, caps, error)) return false;
        pauseMs(400);   // Main notices the new device through inotify; a press sent before that is lost
        for (const KeyStroke &s : strokes) {
            bool ok = true;
            for (int code : s.codes) ok = ok && copy.set(code, 1);
            pauseMs(s.holdMs);
            for (size_t i = s.codes.size(); i-- > 0;) ok = copy.set(s.codes[i], 0) && ok;   // everything goes up again, even after a failure
            if (!ok) { error = std::string("writing to the virtual controller failed: ") + std::strerror(errno); return false; }
            pauseMs(s.gapMs);
        }
        pauseMs(100);
        return true;
    }

    bool send(const std::vector<KeyStroke> &strokes, std::string &error) override {
        UinputKeys keyboard;
        if (!keyboard.open(error)) return false;
        pauseMs(400);   // Main notices the new device through inotify; a key sent before that is lost
        for (const KeyStroke &s : strokes) {
            bool ok = true;
            for (int code : s.codes) ok = ok && keyboard.key(code, 1);
            pauseMs(s.holdMs);
            for (size_t i = s.codes.size(); i-- > 0;) ok = keyboard.key(s.codes[i], 0) && ok;   // every key goes up again, even after a failure
            if (!ok) { error = std::string("writing to the virtual keyboard failed: ") + std::strerror(errno); return false; }
            pauseMs(s.gapMs);
        }
        pauseMs(100);
        return true;
    }
};

}  // namespace

std::shared_ptr<KeyInput> makeKeyInput() { return std::make_shared<DeviceKeys>(); }
std::function<std::string()> makeBackupLists() { return [] { return storage::backupLists(); }; }

}  // namespace api
