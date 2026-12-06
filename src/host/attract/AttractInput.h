#pragma once

// What a button, key or direction means while the attract mode runs (docs: _vnext/ATTRACT-MODE.md, "Input scheme"):
//   Start or A (the confirm button)  -> Play   (control goes to the game; the rotation ends for good)
//   Select (or Tab)                  -> Next   (the next game)
//   the main menu button             -> Menu   (the Main opens the OSD; the rotation ends, the game stays)
//   any other button, key or firm direction -> Back (back to the GUI)
// Pure logic on raw evdev numbers (copied here so the host tests build anywhere); no I/O. Lean helper: standard library only.

#include <cstdint>
#include <map>
#include <set>

namespace attract {

enum class Action { None, Play, Next, Back, Menu };

namespace code {
constexpr int kEvSyn = 0, kEvKey = 1, kEvRel = 2, kEvAbs = 3;
constexpr int kSynDropped = 3;
constexpr int kKeyEnter = 28, kKeyTab = 15, kKeySpace = 57, kKeyF12 = 88, kKeyKpEnter = 96, kKeyMenu = 139, kKeySelect = 0x161;
constexpr int kBtnMouse = 0x110, kBtnTrigger = 0x120;
constexpr int kBtnSouth = 0x130, kBtnEast = 0x131, kBtnNorth = 0x133, kBtnWest = 0x134, kBtnTl = 0x136, kBtnTr = 0x137;
constexpr int kBtnSelect = 0x13a, kBtnStart = 0x13b, kBtnMode = 0x13c;
constexpr int kAbsX = 0, kAbsY = 1, kAbsZ = 2, kAbsRx = 3, kAbsRy = 4, kAbsRz = 5, kAbsGas = 0x09, kAbsBrake = 0x0a;
constexpr int kAbsHat0X = 0x10, kAbsHat3Y = 0x17;
}  // namespace code

// One input device. Feed it what the kernel reports; it answers with the action the event means, if any.
class DeviceClassifier {
public:
    // `generic`: an old eight-button joystick (BTN_TRIGGER.. and no BTN_SOUTH), whose buttons the GUI maps by position
    // (button 6 = Select, 7 = Start). `confirmOnRight`: the user's choice of the right face button as "A".
    DeviceClassifier(bool generic, bool confirmOnRight) : generic_(generic), confirmOnRight_(confirmOnRight) {}

    // An axis found at open time: its range and the value it rests at. A direction needs a firm push (about a quarter of the
    // range from the centre, as in the GUI); an axis that rests at its minimum is a trigger and counts once it is half way.
    void addAxis(int axis, int minimum, int maximum, int value);
    // A key or axis that is already down when the device is opened (or after a SYN_DROPPED) does not count until it was let go once.
    void markKeyHeld(int key) { heldKeys_.insert(key); }
    void markAxisHeld(int axis);
    void resetHeld() { heldKeys_.clear(); for (auto &entry : axes_) entry.second.pushed = true; }

    Action key(int key, int value);          // value: 1 press, 0 release, 2 repeat
    Action abs(int axis, int value);

    static Action classifyKey(int key, bool confirmOnRight);

private:
    struct Axis {
        int center = 0, threshold = 1;
        bool trigger = false;
        bool pushed = false;   // currently beyond the threshold (or held at open time: waits for a release)
    };
    bool generic_;
    bool confirmOnRight_;
    std::set<int> heldKeys_;
    std::map<int, Axis> axes_;
    std::map<int, int> hats_;   // hat axis -> last value, for edges
};

}  // namespace attract
