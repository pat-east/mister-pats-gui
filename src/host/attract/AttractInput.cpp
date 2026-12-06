#include "attract/AttractInput.h"

#include <algorithm>
#include <cstdlib>

namespace attract {
namespace {

// Joystick button n (BTN_TRIGGER + n) -> gamepad button, as the GUI's Input.cpp does for eight-button pads.
int genericToGamepad(int key) {
    static const int kButtons[8] = {code::kBtnSouth, code::kBtnEast, code::kBtnNorth, code::kBtnWest,
                                    code::kBtnTl, code::kBtnTr, code::kBtnSelect, code::kBtnStart};
    if (key >= code::kBtnTrigger && key < code::kBtnTrigger + 8) return kButtons[key - code::kBtnTrigger];
    return key;
}

bool isHat(int axis) { return axis >= code::kAbsHat0X && axis <= code::kAbsHat3Y; }
bool isStickAxis(int axis) { return axis >= code::kAbsX && axis <= code::kAbsRz && axis != code::kAbsZ && axis != code::kAbsRz; }
bool isTriggerCapable(int axis) { return axis == code::kAbsZ || axis == code::kAbsRz || axis == code::kAbsGas || axis == code::kAbsBrake; }

}  // namespace

Action DeviceClassifier::classifyKey(int key, bool confirmOnRight) {
    const int confirm = confirmOnRight ? code::kBtnEast : code::kBtnSouth;
    if (key == code::kBtnStart || key == confirm || key == code::kKeyEnter || key == code::kKeyKpEnter || key == code::kKeySpace)
        return Action::Play;
    if (key == code::kBtnSelect || key == code::kKeySelect || key == code::kKeyTab) return Action::Next;
    if (key == code::kBtnMode || key == code::kKeyF12 || key == code::kKeyMenu) return Action::Menu;
    return Action::Back;
}

void DeviceClassifier::addAxis(int axis, int minimum, int maximum, int value) {
    const int range = maximum - minimum;
    if (range <= 0 || isHat(axis)) return;
    Axis state;
    // An axis that rests at its minimum is a trigger (only the trigger-like axes can be one); everything else is a stick or lever.
    state.trigger = isTriggerCapable(axis) && minimum == 0 && value <= minimum + range / 10;
    if (!state.trigger && !isStickAxis(axis) && !isTriggerCapable(axis)) return;   // throttle, wheel, ... are not directions
    state.center = state.trigger ? minimum : minimum + range / 2;
    state.threshold = state.trigger ? std::max(1, range / 2) : std::max(1, int(range * 0.245));
    const int offset = std::abs(value - state.center);
    state.pushed = offset >= state.threshold;   // already down at open time: waits for a release
    axes_[axis] = state;
}

void DeviceClassifier::markAxisHeld(int axis) {
    auto found = axes_.find(axis);
    if (found != axes_.end()) found->second.pushed = true;
}

Action DeviceClassifier::key(int key, int value) {
    const int mapped = generic_ ? genericToGamepad(key) : key;
    if (value == 0) { heldKeys_.erase(key); return Action::None; }
    if (value != 1) return Action::None;
    if (heldKeys_.count(key)) return Action::None;   // was down before we looked
    return classifyKey(mapped, confirmOnRight_);
}

Action DeviceClassifier::abs(int axis, int value) {
    if (isHat(axis)) {
        int &last = hats_[axis];
        const bool was = last != 0;
        last = value;
        return (value != 0 && !was) ? Action::Back : Action::None;
    }
    auto found = axes_.find(axis);
    if (found == axes_.end()) return Action::None;
    Axis &state = found->second;
    const bool now = std::abs(value - state.center) >= state.threshold && (!state.trigger || value > state.center);
    const bool was = state.pushed;
    state.pushed = now;
    return (now && !was) ? Action::Back : Action::None;
}

}  // namespace attract
