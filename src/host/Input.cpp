#include "TriggerProbe.h"
#include "Input.h"

#include "DebugLog.h"
#include "KeyText.h"
#include "KeyboardMap.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

namespace {

constexpr int kRepeatDelayMs = 380;
constexpr int kRepeatRateMs = 85;
constexpr int kAxisThreshold = 16000;

// The MiSTer binary mirrors what it reads onto its own uinput device. Reading both that and
// the physical pad would count every press twice.
const char *kIgnoredDevices[] = {"MiSTer virtual input"};

bool isIgnored(const char *name) {
    for (const char *ignored : kIgnoredDevices)
        if (std::strcmp(name, ignored) == 0) return true;
    return false;
}

// The pad's buttons as runs of consecutive key codes ("0x130-0x139,0x220-0x223"): the gamepad/joystick range 0x120..0x13e and the
// four D-pad keys, the same set the controller test lists. Which codes a pad reports is what decides whether its buttons arrive
// where this GUI expects them, so a bug report with the log line already says it.
std::string keyRanges(const std::bitset<768> &caps) {
    std::string out;
    auto add = [&](unsigned first, unsigned last) {
        char buf[32];
        if (first == last) std::snprintf(buf, sizeof(buf), "0x%03x", first);
        else std::snprintf(buf, sizeof(buf), "0x%03x-0x%03x", first, last);
        if (!out.empty()) out += ",";
        out += buf;
    };
    for (unsigned lo : {unsigned(BTN_TRIGGER), unsigned(BTN_DPAD_UP)}) {
        const unsigned hi = lo == unsigned(BTN_TRIGGER) ? unsigned(BTN_THUMBR) : unsigned(BTN_DPAD_RIGHT);
        for (unsigned code = lo; code <= hi;) {
            if (!caps[code]) { ++code; continue; }
            unsigned last = code;
            while (last + 1 <= hi && caps[last + 1]) ++last;
            add(code, last);
            code = last + 1;
        }
    }
    return out.empty() ? "none" : out;
}

} // namespace

int64_t nowMs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

Input::~Input() { releaseAll(); }

void Input::forget(size_t slot) {
    Device &device = devices_[slot];
    if (favoriteDeviceIndex_ == device.index) favoriteDeviceIndex_ = -1;
    if (device.fd >= 0) {
        if (exclusive_) ioctl(device.fd, EVIOCGRAB, 0);
        close(device.fd);
    }
    // Free the number so the next scan picks up whatever takes its place.
    opened_[device.index] = false;
    device.fd = -1;
    device.lock.reset();
    // The release of a held direction can never arrive from a pad that is gone; without this the
    // auto-repeat would keep scrolling forever.
    heldDirection_ = Action::None;
}

void Input::discardPending() {
    for (Device &d : devices_) {
        input_event ev{};
        while (d.fd >= 0 && read(d.fd, &ev, sizeof(ev)) == sizeof(ev)) {}
        d.hatX = d.hatY = d.axisX = d.axisY = 0;
        d.lock.reset();
    }
    heldDirection_ = Action::None;
    startHold_.dev = selectHold_.dev = -1;
    shiftHeld_ = ctrlHeld_ = false;
    favoriteDeviceIndex_ = removeDeviceIndex_ = -1;
}

void Input::releaseAll() {
    for (Device &d : devices_) {
        if (d.fd < 0) continue;
        if (exclusive_) ioctl(d.fd, EVIOCGRAB, 0);
        close(d.fd);
        d.fd = -1;
    }
    devices_.clear();
    for (bool &opened : opened_) opened = false;
    heldDirection_ = Action::None;
    favoriteDeviceIndex_ = -1;
}

void Input::rescan() {
    for (int i = 0; i < 64; ++i) {
        if (opened_[i]) continue;

        char path[64];
        std::snprintf(path, sizeof(path), "/dev/input/event%d", i);
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;

        char name[256] = "?";
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);

        if (isIgnored(name)) {
            close(fd);
            opened_[i] = true;   // do not reopen it on the next scan
            continue;
        }

        if (exclusive_) ioctl(fd, EVIOCGRAB, 1);

        opened_[i] = true;
        Device device;
        device.fd = fd;
        device.index = i;
        device.name = name;

        // The kernel's own vendor/product for this evdev node — not the same thing lsusb
        // reports for the underlying USB hardware (see docs/CONTROLLER.md: confirmed to differ
        // for a Wireless Receiver's Xbox 360 pads this project ran into). Anything that keys
        // off a controller's identity the way MiSTer itself does must read it this way.
        input_id id{};
        if (ioctl(fd, EVIOCGID, &id) == 0) {
            device.vendor = id.vendor;
            device.product = id.product;
        }

        // Phys and Uniq the way /proc/bus/input/devices prints them (the same kernel fields); empty when the node has none.
        char text[256];
        text[0] = 0;
        if (ioctl(fd, EVIOCGPHYS(sizeof(text) - 1), text) >= 0) { text[sizeof(text) - 1] = 0; device.phys = text; }
        text[0] = 0;
        if (ioctl(fd, EVIOCGUNIQ(sizeof(text) - 1), text) >= 0) { text[sizeof(text) - 1] = 0; device.uniq = text; }

        probeTrigger(fd, ABS_Z, device.triggerLeftThreshold);
        probeTrigger(fd, ABS_RZ, device.triggerRightThreshold);
        device.hasHat = probeHat(fd);
        device.genericButtons = probeGenericButtons(fd);
        probeKeyCaps(fd, device.keyCaps);
        device.shiftedXbox = isShiftedXbox(device.keyCaps);
        device.sonyLayout = device.vendor == 0x054c;
        probeAxis(fd, ABS_X, device.axisCenterX, device.axisThresholdX);
        probeAxis(fd, ABS_Y, device.axisCenterY, device.axisThresholdY);
        {
            // One line per opened pad, so a report about a pad that behaves oddly can come with
            // what it actually advertises (see docs/CONTROLLER.md).
            int32_t loX = 0, hiX = 0, loY = 0, hiY = 0;
            input_absinfo info{};
            if (ioctl(fd, EVIOCGABS(ABS_X), &info) == 0) { loX = info.minimum; hiX = info.maximum; }
            if (ioctl(fd, EVIOCGABS(ABS_Y), &info) == 0) { loY = info.minimum; hiY = info.maximum; }
            char line[512];
            std::snprintf(line, sizeof(line),
                          "input: opened event%d \"%s\" %04x:%04x hat=%d generic-buttons=%d "
                          "x=%d..%d (centre %d, trigger %d) y=%d..%d (centre %d, trigger %d) keys=%s",
                          i, name, unsigned(device.vendor), unsigned(device.product),
                          device.hasHat ? 1 : 0, device.genericButtons ? 1 : 0, int(loX), int(hiX),
                          device.axisCenterX, device.axisThresholdX, int(loY), int(hiY),
                          device.axisCenterY, device.axisThresholdY, keyRanges(device.keyCaps).c_str());
            DebugLog::info(line);
        }
        devices_.push_back(device);
    }
}

void Input::probeTrigger(int fd, uint16_t code, int &threshold) {
    threshold = 0;

    input_absinfo info{};
    if (ioctl(fd, EVIOCGABS(code), &info) < 0) return;

    // A trigger rests at its minimum and only climbs (TriggerProbe.h); an axis that rests in the middle, like the unused ABS_Z of an arcade
    // encoder, is noise and must not move the list.
    threshold = triggerThreshold(info.minimum, info.maximum, info.value);
}

bool Input::probeHat(int fd) {
    unsigned long bits[(ABS_MAX / (8 * sizeof(unsigned long))) + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(bits)), bits) < 0) return false;

    const size_t bitsPerWord = 8 * sizeof(unsigned long);
    return (bits[ABS_HAT0X / bitsPerWord] >> (ABS_HAT0X % bitsPerWord)) & 1;
}

namespace {
// Joystick button n (BTN_TRIGGER + n) -> gamepad button, by physical position on an
// eight-button pad: 0 bottom, 1 right, 2 left, 3 top, 4/5 shoulders, 6 select, 7 start.
// This matches the iBuffalo entry in SDL's gamecontrollerdb (b:b0 a:b1 y:b2 x:b3 ...).
const uint16_t kGenericButtons[8] = {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST,
                                     BTN_TL, BTN_TR, BTN_SELECT, BTN_START};
} // namespace

void Input::probeAxis(int fd, uint16_t code, int &center, int &threshold) {
    center = 0;
    threshold = kAxisThreshold;

    input_absinfo info{};
    if (ioctl(fd, EVIOCGABS(code), &info) < 0) return;
    const int range = info.maximum - info.minimum;
    if (range <= 0) return;

    // About half way out from the centre — what 16000 is on the usual +-32767 stick.
    center = info.minimum + range / 2;
    threshold = std::max(1, int(range * 0.245));
}

bool Input::probeGenericButtons(int fd) {
    unsigned long bits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return false;

    const size_t bitsPerWord = 8 * sizeof(unsigned long);
    auto has = [&](unsigned code) { return (bits[code / bitsPerWord] >> (code % bitsPerWord)) & 1; };
    return has(BTN_TRIGGER) && !has(BTN_SOUTH) && !has(BTN_EAST);
}

void Input::probeKeyCaps(int fd, std::bitset<768> &caps) {
    caps.reset();
    unsigned long bits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0) return;

    const size_t bitsPerWord = 8 * sizeof(unsigned long);
    for (size_t code = 0; code < caps.size() && code <= KEY_MAX; ++code)
        if ((bits[code / bitsPerWord] >> (code % bitsPerWord)) & 1) caps.set(code);
}

uint16_t Input::gamepadCode(uint16_t code) {
    if (code >= BTN_TRIGGER && code < BTN_TRIGGER + 8) return kGenericButtons[code - BTN_TRIGGER];
    return code;
}

namespace {
// Kernel code (hid-input numbers the usages 1..10 from 0x130 on) -> the code an Xbox pad reports: A B X Y LB RB View Menu LS RS.
const uint16_t kShiftedXbox[10] = {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_THUMBL, BTN_THUMBR};
} // namespace

bool Input::isShiftedXbox(const std::bitset<768> &caps) {
    for (unsigned code = BTN_TRIGGER; code <= BTN_THUMBR; ++code)
        if (caps[code] != (code >= BTN_SOUTH && code <= BTN_TR2)) return false;
    return true;
}

uint16_t Input::shiftedXboxCode(uint16_t code) {
    if (code >= BTN_SOUTH && code <= BTN_TR2) return kShiftedXbox[code - BTN_SOUTH];
    return code;
}

uint16_t Input::shiftedXboxRaw(uint16_t code) {
    for (uint16_t i = 0; i < 10; ++i)
        if (kShiftedXbox[i] == code) return uint16_t(BTN_SOUTH + i);
    return code;
}

uint16_t Input::sonyCode(uint16_t code) {
    if (code == BTN_NORTH) return BTN_WEST;
    if (code == BTN_WEST) return BTN_NORTH;
    return code;
}

uint16_t Input::joystickCode(uint16_t code) {
    for (uint16_t i = 0; i < 8; ++i)
        if (kGenericButtons[i] == code) return uint16_t(BTN_TRIGGER + i);
    return code;
}

void Input::emitDirection(Action action, bool pressed, std::vector<Action> &out) {
    if (pressed) {
        if (favoriteDeviceIndex_ >= 0) favoriteCanceled_ = true;
        if (removeDeviceIndex_ >= 0) removeCanceled_ = true;
        out.push_back(action);
        heldDirection_ = action;
        heldSince_ = nowMs();
        lastRepeat_ = heldSince_;
    } else if (heldDirection_ == action) {
        heldDirection_ = Action::None;
    }
}

void Input::handleStartSelect(const Device &device, uint16_t code, int32_t value, std::vector<Action> &out) {
    const bool isStart = code == BTN_START;
    PadButtonHold &mine = isStart ? startHold_ : selectHold_;
    PadButtonHold &other = isStart ? selectHold_ : startHold_;
    if (value == 1) {
        mine.dev = device.index;
        mine.used = false;
        if (other.dev == device.index) {   // the other one is down on the same pad: one chord, neither acts alone
            mine.used = other.used = true;
            out.push_back(Action::MenuChord);
        }
    } else if (value == 0 && mine.dev == device.index) {
        if (!mine.used) out.push_back(isStart ? Action::Start : Action::Select);
        mine.dev = -1;
    }
}

void Input::handleKey(const Device &device, uint16_t code, int32_t value, std::vector<Action> &out) {
    const bool pressed = value != 0;

    // The physical keyboard. Shift types capitals while an on-screen keyboard is open; otherwise a Shift pressed and released on its
    // own is Select (and Shift + Return is Start + Select together). Ctrl only changes the arrow keys, see below.
    if (keymap::isCtrl(code)) {
        ctrlHeld_ = pressed;
        return;
    }
    if (keymap::isShift(code)) {
        shiftHeld_ = pressed;
        if (!textMode_ && value != 2) handleStartSelect(device, BTN_SELECT, value, out);
        return;
    }
    if (value == 1 && shiftHeld_ && selectHold_.dev == device.index) selectHold_.used = true;   // Shift + another key is not a Select
    if (textMode_) {
        // An on-screen keyboard is open: the keyboard types. A key that types is taken whole (press, auto-repeat and release), so
        // F, V, Q, comma, dot, Space and Enter never also act as shortcuts. Escape and the arrows keep their usual jobs (cancel, move).
        const bool isEnter = code == KEY_ENTER || code == KEY_KPENTER;
        const char typed = code < 128 ? keytext::keyChar(code, shiftHeld_) : 0;
        if (isEnter || code == KEY_BACKSPACE || typed != 0) {
            if (!pressed) return;                                   // a release does nothing
            if (code == KEY_BACKSPACE) out.push_back(Action::Delete);      // value 2 is the kernel's repeat: a held key keeps deleting
            else if (isEnter) { if (value == 1) out.push_back(Action::Start); }   // Enter is Done, once
            else out.push_back(textAction(typed));
            return;
        }
    } else if (code == KEY_S) {
        if (value == 1) out.push_back(Action::Search);              // S: the search field of the tab, with the keyboard
        return;
    }
    if (!textMode_) {
        const int tab = keymap::tabNumberOf(code);
        if (tab != 0) {
            if (value == 1) out.push_back(tabAction(tab));
            return;
        }
    }
    // A key that stands for a pad button (keymap::roleOf): from here on it travels as that button, but without the swap of "the right
    // button confirms", which is for pads.
    bool fromKey = false;
    if (!textMode_) {
        if (ctrlHeld_ && value == 2 && (code == KEY_LEFT || code == KEY_RIGHT)) return;   // Ctrl + arrow switches the tab once per press
        const keymap::Role role = keymap::roleOf(code, ctrlHeld_ && value == 1);
        const uint16_t button = role == keymap::Role::Confirm ? BTN_SOUTH : role == keymap::Role::Back ? BTN_EAST
            : role == keymap::Role::Start ? BTN_START : role == keymap::Role::X ? BTN_NORTH : role == keymap::Role::Y ? BTN_WEST
            : role == keymap::Role::L1 ? BTN_TL : role == keymap::Role::R1 ? BTN_TR : 0;
        if (button != 0) {
            if (value == 2) return;   // a held key does not repeat its button
            code = button;
            fromKey = true;
        }
    }
    if (device.genericButtons) code = gamepadCode(code);
    else if (device.shiftedXbox) code = shiftedXboxCode(code);
    else if (device.sonyLayout) code = sonyCode(code);   // Triangle is the top button, as Y on an Xbox pad (issue #14)
    // "The right button confirms": the two face buttons swap their jobs for the GUI's navigation.
    if (confirmOnRight_ && !fromKey) {
        if (code == BTN_SOUTH) code = BTN_EAST;
        else if (code == BTN_EAST) code = BTN_SOUTH;
    }

    // On the controllers used with this GUI, the raw north/west codes arrive opposite
    // to their Xbox-labelled physical positions: north is the left X face button.
    if (code == BTN_NORTH || code == KEY_F) {
        if (value == 1 && favoriteDeviceIndex_ < 0) {
            favoriteDeviceIndex_ = device.index;
            favoriteSince_ = nowMs();
            favoriteTriggered_ = false;
            favoriteCanceled_ = false;
            out.push_back(Action::FaceXPress);
        } else if (value == 0 && favoriteDeviceIndex_ == device.index) {
            favoriteDeviceIndex_ = -1;
        }
        return;
    }
    if (value == 1 && favoriteDeviceIndex_ >= 0) favoriteCanceled_ = true;

    // B: Back right away, and a hold timer beside it.
    if (code == BTN_EAST || code == KEY_ESC || code == KEY_BACKSPACE) {
        if (value == 1) {
            if (removeDeviceIndex_ < 0) {
                removeDeviceIndex_ = device.index;
                removeSince_ = nowMs();
                removeTriggered_ = false;
                removeCanceled_ = false;
            }
            out.push_back(Action::Back);
        } else if (value == 0 && removeDeviceIndex_ == device.index) {
            removeDeviceIndex_ = -1;
        }
        return;
    }
    if (value == 1 && removeDeviceIndex_ >= 0) removeCanceled_ = true;

    // Some pads report the D-pad as BTN_DPAD_* keys in addition to the ABS_HAT0X/Y axes
    // handled in handleAbs; acting on both would move the cursor twice per press.
    switch (code) {
    case KEY_UP:    emitDirection(Action::Up, pressed, out); return;
    case KEY_DOWN:  emitDirection(Action::Down, pressed, out); return;
    case KEY_LEFT:  emitDirection(Action::Left, pressed, out); return;
    case KEY_RIGHT: emitDirection(Action::Right, pressed, out); return;
    case BTN_DPAD_UP:    if (!device.hasHat) emitDirection(Action::Up, pressed, out); return;
    case BTN_DPAD_DOWN:  if (!device.hasHat) emitDirection(Action::Down, pressed, out); return;
    case BTN_DPAD_LEFT:  if (!device.hasHat) emitDirection(Action::Left, pressed, out); return;
    case BTN_DPAD_RIGHT: if (!device.hasHat) emitDirection(Action::Right, pressed, out); return;
    default: break;
    }

    if (code == BTN_START || code == BTN_SELECT) { handleStartSelect(device, code, value, out); return; }

    if (!pressed) return;

    switch (code) {
    case BTN_SOUTH: case KEY_SPACE:
        out.push_back(Action::Confirm);
        break;
    case BTN_EAST: case KEY_ESC: case KEY_BACKSPACE:
        out.push_back(Action::Back);
        break;
    case KEY_SELECT:
        out.push_back(Action::Select);
        break;
    case BTN_WEST: case KEY_V:
        out.push_back(Action::CycleView);
        break;
    case BTN_TL: case KEY_PAGEUP:
        out.push_back(Action::TabPrev);
        break;
    case BTN_TR: case KEY_PAGEDOWN: case KEY_TAB:
        out.push_back(Action::TabNext);
        break;
    case BTN_TL2: case KEY_COMMA:
        out.push_back(Action::JumpPrev);
        break;
    case BTN_TR2: case KEY_DOT:
        out.push_back(Action::JumpNext);
        break;
    case BTN_MODE: case KEY_HOME:
        out.push_back(Action::Profile);
        break;
    case KEY_Q:
        out.push_back(Action::Quit);
        break;
    default:
        break;
    }
}

// A direction the lock ignored goes to the debug log, a few lines at most, so that the window can be tuned with what a real lever does
// (which switch closed, how long after the last one let go).
void Input::logIgnoredDirection(const Device &device, const DirectionLock::Change &change, int64_t now) {
    if (ignoredLogged_ >= 60 || now - lastIgnoredLogMs_ < 300) return;
    ++ignoredLogged_;
    lastIgnoredLogMs_ = now;
    const auto name = [](DirectionLock::Dir d) {
        switch (d) {
            case DirectionLock::Dir::Up: return "up";
            case DirectionLock::Dir::Down: return "down";
            case DirectionLock::Dir::Left: return "left";
            case DirectionLock::Dir::Right: return "right";
            default: return "none";
        }
    };
    char message[200];
    if (change.rebound)
        std::snprintf(message, sizeof(message), "input: event%d: %s ignored, %lld ms after the lever let go of another direction (spring-back)",
                      device.index, name(change.ignored), (long long)change.sinceRelease);
    else
        std::snprintf(message, sizeof(message), "input: event%d: %s ignored, another direction (%s) is held", device.index,
                      name(change.ignored), name(device.lock.owner()));
    DebugLog::info(message);
}

void Input::applyDirectionLock(Device &device, std::vector<Action> &out) {
    const auto toAction = [](DirectionLock::Dir d) {
        switch (d) {
            case DirectionLock::Dir::Up: return Action::Up;
            case DirectionLock::Dir::Down: return Action::Down;
            case DirectionLock::Dir::Left: return Action::Left;
            case DirectionLock::Dir::Right: return Action::Right;
            default: return Action::None;
        }
    };
    // negative is left / up on every axis and hat (the same rule as before)
    const bool left = device.hatX < 0 || device.axisX < 0, right = device.hatX > 0 || device.axisX > 0;
    const bool up = device.hatY < 0 || device.axisY < 0, down = device.hatY > 0 || device.axisY > 0;
    const int64_t now = int64_t(nowMs());
    const DirectionLock::Change change = device.lock.update(up, down, left, right, now);
    if (change.ignored != DirectionLock::Dir::None) logIgnoredDirection(device, change, now);
    if (change.released != DirectionLock::Dir::None) emitDirection(toAction(change.released), false, out);
    if (change.pressed != DirectionLock::Dir::None) emitDirection(toAction(change.pressed), true, out);
}

void Input::handleAbs(Device &device, uint16_t code, int32_t value, std::vector<Action> &out) {
    // D-pads arrive as a hat on most pads, analogue sticks as scaled axes. The lambda only records which way an axis is
    // pushed; applyDirectionLock() then decides what moves the cursor (one direction at a time).
    auto axis = [&](int &state, int threshold, int center = 0) {
        const int offset = value - center;
        state = (offset <= -threshold) ? -1 : (offset >= threshold ? 1 : 0);
    };

    // Triggers fire once per pull; holding one down must not run through the alphabet.
    auto trigger = [&](int &state, Action action, int threshold) {
        const int next = triggerPulled(state != 0, value, threshold) ? 1 : 0;
        if (next == state) return;
        state = next;
        if (next) out.push_back(action);
    };

    switch (code) {
    case ABS_HAT0X: axis(device.hatX, 1); applyDirectionLock(device, out); break;
    case ABS_HAT0Y: axis(device.hatY, 1); applyDirectionLock(device, out); break;
    case ABS_X:     axis(device.axisX, device.axisThresholdX, device.axisCenterX); applyDirectionLock(device, out); break;
    case ABS_Y:     axis(device.axisY, device.axisThresholdY, device.axisCenterY); applyDirectionLock(device, out); break;
    case ABS_Z:
        if (device.triggerLeftThreshold)
            trigger(device.triggerLeft, Action::JumpPrev, device.triggerLeftThreshold);
        break;
    case ABS_RZ:
        if (device.triggerRightThreshold)
            trigger(device.triggerRight, Action::JumpNext, device.triggerRightThreshold);
        break;
    default: break;
    }
}

// True while any pad still has a direction pressed, judged by the kernel's own state. The repeat
// relies on seeing the release event; if that was lost (dropped events, a pad that fell asleep)
// this is what stops the cursor from running away on its own.
bool Input::anyDirectionPressed() const {
    for (size_t slot = 0; slot < devices_.size(); ++slot) {
        const int s = int(slot);
        for (uint16_t code : {uint16_t(KEY_UP), uint16_t(KEY_DOWN), uint16_t(KEY_LEFT), uint16_t(KEY_RIGHT),
                              uint16_t(BTN_DPAD_UP), uint16_t(BTN_DPAD_DOWN), uint16_t(BTN_DPAD_LEFT),
                              uint16_t(BTN_DPAD_RIGHT)})
            if (keyState(s, code)) return true;
        if (absValue(s, ABS_HAT0X) != 0 || absValue(s, ABS_HAT0Y) != 0) return true;
        if (axisDirection(s, ABS_X) != 0 || axisDirection(s, ABS_Y) != 0) return true;
    }
    return false;
}

void Input::appendRepeats(std::vector<Action> &out) {
    if (heldDirection_ == Action::None) return;

    const int64_t now = nowMs();
    if (now - heldSince_ < kRepeatDelayMs) return;
    if (now - lastRepeat_ < kRepeatRateMs) return;

    if (!anyDirectionPressed()) {
        DebugLog::warn("input: direction repeat stopped, the release event was lost");
        heldDirection_ = Action::None;
        return;
    }

    lastRepeat_ = now;
    out.push_back(heldDirection_);
}

bool Input::favoriteHoldActive() const {
    return favoriteDeviceIndex_ >= 0 && !favoriteCanceled_ && !favoriteTriggered_;
}

float Input::favoriteHoldProgress() const {
    if (!favoriteHoldActive()) return 0.0f;
    return std::min(1.0f, float(nowMs() - favoriteSince_) / kFavoriteHoldMs);
}

void Input::cancelFavoriteHold() { favoriteCanceled_ = true; }

bool Input::removeHoldActive() const {
    return removeDeviceIndex_ >= 0 && !removeCanceled_ && !removeTriggered_;
}

float Input::removeHoldProgress() const {
    if (!removeHoldActive()) return 0.0f;
    return std::min(1.0f, float(nowMs() - removeSince_) / kRemoveHoldMs);
}

void Input::cancelRemoveHold() { removeCanceled_ = true; }

std::vector<Action> Input::poll(int timeoutMs) {
    std::vector<Action> out;

    std::vector<pollfd> pfds;
    pfds.reserve(devices_.size());
    for (const Device &d : devices_) pfds.push_back({d.fd, POLLIN, 0});

    if (!pfds.empty() && ::poll(pfds.data(), pfds.size(), timeoutMs) > 0) {
        bool lost = false;

        for (size_t i = 0; i < pfds.size(); ++i) {
            // A pad that goes to sleep leaves its node behind as a dead descriptor. Without
            // noticing that, we would hold the corpse and never open its replacement — which
            // looks exactly like the controller having stopped working.
            if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                std::printf("input: /dev/input/event%d disconnected\n", devices_[i].index);
                forget(i);
                lost = true;
                continue;
            }

            if (!(pfds[i].revents & POLLIN)) continue;

            input_event ev{};
            ssize_t got;
            while ((got = read(pfds[i].fd, &ev, sizeof(ev))) == sizeof(ev)) {
                if (ev.type == EV_SYN && ev.code == SYN_DROPPED) {
                    // The kernel dropped events (our buffer overflowed while the GUI was busy), so a
                    // release may be among them. Forget what we think is held rather than repeat it forever.
                    Device &lost = devices_[i];
                    lost.hatX = lost.hatY = lost.axisX = lost.axisY = 0;
                    lost.lock.reset();
                    heldDirection_ = Action::None;
                } else if (ev.type == EV_KEY) handleKey(devices_[i], ev.code, ev.value, out);
                else if (ev.type == EV_ABS) handleAbs(devices_[i], ev.code, ev.value, out);
            }

            if (got < 0 && errno == ENODEV) {
                std::printf("input: /dev/input/event%d vanished\n", devices_[i].index);
                forget(i);
                lost = true;
            }
        }

        if (lost) {
            devices_.erase(std::remove_if(devices_.begin(), devices_.end(),
                                          [](const Device &d) { return d.fd < 0; }),
                           devices_.end());
            rescan();
        }
    } else if (pfds.empty()) {
        // Nothing to read from; still pace the caller's loop.
        timespec ts{0, long(timeoutMs) * 1000000L};
        nanosleep(&ts, nullptr);
    }

    appendRepeats(out);
    if (favoriteHoldActive() && nowMs() - favoriteSince_ >= kFavoriteHoldMs) {
        favoriteTriggered_ = true;
        out.push_back(Action::ToggleFavorite);
    }
    if (removeHoldActive() && nowMs() - removeSince_ >= kRemoveHoldMs) {
        removeTriggered_ = true;
        out.push_back(Action::RemoveRecent);
    }
    return out;
}

std::vector<Input::DeviceInfo> Input::listDevices() const {
    std::vector<DeviceInfo> out;
    out.reserve(devices_.size());
    for (size_t i = 0; i < devices_.size(); ++i) {
        const Device &d = devices_[i];
        DeviceInfo info;
        info.slot = int(i);
        info.eventNumber = d.index;
        info.name = d.name;
        info.vendor = d.vendor;
        info.product = d.product;
        info.hasHat = d.hasHat;
        for (size_t c = 0x120; c <= 0x13e && c < d.keyCaps.size(); ++c)
            if (d.keyCaps[c]) { info.hasPadButtons = true; break; }
        info.phys = d.phys;
        info.uniq = d.uniq;
        out.push_back(info);
    }
    return out;
}

int Input::findSlot(int eventNumber) const {
    for (size_t i = 0; i < devices_.size(); ++i)
        if (devices_[i].index == eventNumber) return int(i);
    return -1;
}

bool Input::keyState(int slot, uint16_t code) const {
    if (slot < 0 || slot >= int(devices_.size())) return false;
    const int fd = devices_[size_t(slot)].fd;
    if (fd < 0) return false;

    unsigned long bits[(KEY_MAX / (8 * sizeof(unsigned long))) + 1] = {};
    if (ioctl(fd, EVIOCGKEY(sizeof(bits)), bits) < 0) return false;

    const size_t bitsPerWord = 8 * sizeof(unsigned long);
    return (bits[code / bitsPerWord] >> (code % bitsPerWord)) & 1;
}

int Input::axisDirection(int slot, uint16_t code) const {
    if (slot < 0 || slot >= int(devices_.size())) return 0;
    const Device &device = devices_[size_t(slot)];
    if (code != ABS_X && code != ABS_Y) return 0;
    const int center = code == ABS_X ? device.axisCenterX : device.axisCenterY;
    const int threshold = code == ABS_X ? device.axisThresholdX : device.axisThresholdY;
    const int offset = absValue(slot, code) - center;
    return offset <= -threshold ? -1 : (offset >= threshold ? 1 : 0);
}

bool Input::isGenericPad(int slot) const {
    return slot >= 0 && slot < int(devices_.size()) && devices_[size_t(slot)].genericButtons;
}

bool Input::keyReported(int slot, uint16_t code) const {
    if (slot < 0 || slot >= int(devices_.size()) || code >= devices_[size_t(slot)].keyCaps.size()) return false;
    return devices_[size_t(slot)].keyCaps[code];
}

bool Input::logicalKeyState(int slot, uint16_t code) const {
    if (slot >= 0 && slot < int(devices_.size()) && devices_[size_t(slot)].genericButtons)
        return keyState(slot, joystickCode(code));
    if (slot >= 0 && slot < int(devices_.size()) && devices_[size_t(slot)].shiftedXbox)
        return keyState(slot, shiftedXboxRaw(code));
    if (slot >= 0 && slot < int(devices_.size()) && devices_[size_t(slot)].sonyLayout)
        return keyState(slot, sonyCode(code));
    return keyState(slot, code);
}

int32_t Input::absValue(int slot, uint16_t code) const {
    if (slot < 0 || slot >= int(devices_.size())) return 0;
    const int fd = devices_[size_t(slot)].fd;
    if (fd < 0) return 0;

    input_absinfo info{};
    if (ioctl(fd, EVIOCGABS(code), &info) < 0) return 0;
    return info.value;
}

bool Input::absInfo(int slot, uint16_t code, int32_t &minimum, int32_t &maximum) const {
    if (slot < 0 || slot >= int(devices_.size())) return false;
    const int fd = devices_[size_t(slot)].fd;
    if (fd < 0) return false;

    input_absinfo info{};
    if (ioctl(fd, EVIOCGABS(code), &info) < 0) return false;
    minimum = info.minimum;
    maximum = info.maximum;
    return true;
}
