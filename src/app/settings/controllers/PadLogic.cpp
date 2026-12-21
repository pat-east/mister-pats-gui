#include "app/settings/controllers/PadLogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace patsgui {
namespace controllers {

const std::vector<uint16_t> &candidateButtonCodes() {
    static const std::vector<uint16_t> codes = [] {
        std::vector<uint16_t> c;
        for (uint16_t k = code::kBtnTrigger; k <= code::kBtnThumbR; ++k) c.push_back(k);   // BTN_TRIGGER..BTN_THUMBR
        c.push_back(code::kBtnDpadUp);
        c.push_back(code::kBtnDpadDown);
        c.push_back(code::kBtnDpadLeft);
        c.push_back(code::kBtnDpadRight);
        return c;
    }();
    return codes;
}

std::string rawCodeHex(uint16_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%03x", unsigned(v));
    return buf;
}

std::string rawCodeName(uint16_t c) {
    // linux/input-event-codes.h: the joystick range 0x120.., the gamepad range 0x130..0x13e and the D-pad keys.
    static const char *const joystick[] = {"BTN_TRIGGER", "BTN_THUMB", "BTN_THUMB2", "BTN_TOP", "BTN_TOP2", "BTN_PINKIE",
                                           "BTN_BASE", "BTN_BASE2", "BTN_BASE3", "BTN_BASE4", "BTN_BASE5", "BTN_BASE6"};
    static const char *const gamepad[] = {"BTN_SOUTH", "BTN_EAST", "BTN_C", "BTN_NORTH", "BTN_WEST", "BTN_Z", "BTN_TL", "BTN_TR",
                                          "BTN_TL2", "BTN_TR2", "BTN_SELECT", "BTN_START", "BTN_MODE", "BTN_THUMBL", "BTN_THUMBR"};
    if (c >= 0x120 && c < 0x120 + 12) return joystick[c - 0x120];
    if (c >= 0x130 && c < 0x130 + 15) return gamepad[c - 0x130];
    switch (c) {
        case code::kBtnDpadUp: return "BTN_DPAD_UP";
        case code::kBtnDpadDown: return "BTN_DPAD_DOWN";
        case code::kBtnDpadLeft: return "BTN_DPAD_LEFT";
        case code::kBtnDpadRight: return "BTN_DPAD_RIGHT";
        default: return rawCodeHex(c);
    }
}

std::vector<CodeRange> reportedRanges(const PadSnapshot &pad) {
    // candidateButtonCodes() is 0x120..0x13e, then the four D-pad keys: runs of consecutive codes become one range.
    std::vector<CodeRange> out;
    const std::vector<uint16_t> &codes = candidateButtonCodes();
    for (size_t i = 0; i < codes.size();) {
        if (!pad.reported[codes[i]]) { ++i; continue; }
        size_t j = i;
        while (j + 1 < codes.size() && codes[j + 1] == codes[j] + 1 && pad.reported[codes[j + 1]]) ++j;
        out.push_back({codes[i], codes[j]});
        i = j + 1;
    }
    return out;
}

int hatEdge(const AxisReading &hat) {
    if (!hat.present) return 0;
    if (!((hat.maximum == 1 && hat.minimum == -1) || (hat.maximum == 2 && hat.minimum == 0))) return 0;
    if (hat.value == hat.minimum) return 1;
    if (hat.value == hat.maximum) return 2;
    return 0;
}

// ---------------------------------------------------------------------------------------------------- input test

void PressHistory::begin(const PadSnapshot &pad) {
    seconds_ = 0.0f;
    held_ = pad.keys;
    entries_.clear();
}

bool PressHistory::update(float dt, const PadSnapshot &pad) {
    seconds_ += dt;
    bool added = false;
    for (uint16_t c : candidateButtonCodes()) {
        if (pad.keys[c] && !held_[c]) {
            entries_.insert(entries_.begin(), Entry{seconds_, c});
            if (entries_.size() > kMax) entries_.pop_back();
            added = true;
        }
    }
    held_ = pad.keys;
    return added;
}

// Tokens: 1 up, 2 down, 3 left, 4 right (the D-pad as the diagram reads it), 5 B (BTN_EAST), 6 A (BTN_SOUTH), 7 any other
// button, 0 nothing. The physical positions: confirm is the bottom button whatever its printed label.
bool KonamiCode::update(const PadSnapshot &pad) {
    static const int kSequence[10] = {1, 1, 2, 2, 3, 4, 3, 4, 5, 6};
    int axisH = pad.axisDirX, axisV = pad.axisDirY;
    if (!pad.genericPad) axisH = axisV = 0;
    int token = 0;
    if (pad.keys[code::kBtnDpadUp] || hatEdge(pad.hats[1]) == 1 || axisV < 0) token = 1;
    else if (pad.keys[code::kBtnDpadDown] || hatEdge(pad.hats[1]) == 2 || axisV > 0) token = 2;
    else if (pad.keys[code::kBtnDpadLeft] || hatEdge(pad.hats[0]) == 1 || axisH < 0) token = 3;
    else if (pad.keys[code::kBtnDpadRight] || hatEdge(pad.hats[0]) == 2 || axisH > 0) token = 4;
    else if (pad.keys[code::kBtnEast]) token = 5;
    else if (pad.keys[code::kBtnSouth]) token = 6;
    else
        for (uint16_t k : candidateButtonCodes())
            if (pad.keys[k]) { token = 7; break; }
    const bool edge = token != 0 && token != previous_;
    previous_ = token;
    if (!edge) return false;
    if (token == kSequence[position_]) {
        if (++position_ < 10) return false;
        position_ = 0;
        return true;
    }
    position_ = token == kSequence[0] ? 1 : 0;
    return false;
}

void InputTestLogic::begin(const PadSnapshot &pad) {
    startHold_ = 0.0f;
    idle_ = 0.0f;
    for (int i = 0; i < 6; ++i) baseline_[i] = pad.connected ? float(pad.axes[i].value) : 0.0f;
}

// ControllersScreen::anyInputActive (CS:337-370): a key, a hat edge, or an axis more than 15 % of its half-range away
// from its own rest reading. Below 15 % the rest reading follows the axis (5 % of the way per call), so a drifting
// sensor never counts; at or above it the reading stays, so a held deflection keeps counting.
bool InputTestLogic::anyActive(const PadSnapshot &pad) {
    for (uint16_t k : candidateButtonCodes())
        if (pad.keys[k]) return true;
    for (const AxisReading &hat : pad.hats)
        if (hatEdge(hat) != 0) return true;

    bool axisActive = false;
    for (int i = 0; i < 6; ++i) {
        const AxisReading &a = pad.axes[i];
        if (!a.present || a.maximum <= a.minimum) continue;
        const float current = float(a.value);
        const float halfRange = float(a.maximum - a.minimum) / 2.0f;
        const float deflection = std::abs(current - baseline_[i]) / halfRange;
        if (deflection > 0.15f) axisActive = true;
        else baseline_[i] += (current - baseline_[i]) * 0.05f;
    }
    return axisActive;
}

InputTestLogic::Outcome InputTestLogic::update(float dt, const PadSnapshot &pad) {
    if (!pad.connected) return Outcome::Disconnected;

    // Hold Start for 5 s. Classic read the raw BTN_START only; a generic pad (an arcade encoder: its buttons are BTN_TRIGGER + n) never sends it, so
    // its Start (the eighth joystick button, see Input::gamepadCode) counts through the logical keys as well.
    if (pad.keys[code::kBtnStart] || pad.logicalKeys[code::kBtnStart]) {
        startHold_ += dt;
        if (startHold_ >= kHoldSeconds) {
            startHold_ = 0.0f;
            return Outcome::Exit;
        }
    } else {
        startHold_ = 0.0f;
    }

    // 30 s with nothing at all happening also leaves (a sub-device of a pad may have no Start).
    if (anyActive(pad)) {
        idle_ = 0.0f;
    } else {
        idle_ += dt;
        if (idle_ >= kIdleSeconds) {
            idle_ = 0.0f;
            return Outcome::Exit;
        }
    }
    return Outcome::Running;
}

// ---------------------------------------------------------------------------------------------------- wizard

const std::vector<WizardStep> &wizardSteps() {
    using H = PadHighlight;
    static const std::vector<WizardStep> steps = {
        {"settings.controllers.step.start", Start, false, H::Start},
        {"settings.controllers.step.dpadRight", DpadRight, false, H::DpadRight},
        {"settings.controllers.step.dpadLeft", DpadLeft, false, H::DpadLeft},
        {"settings.controllers.step.dpadDown", DpadDown, false, H::DpadDown},
        {"settings.controllers.step.dpadUp", DpadUp, false, H::DpadUp},
        // MiSTer's own A/B/X/Y slots follow SNES positions (right A, bottom B, top X, left Y), so each Xbox-position
        // prompt writes the slot of the same physical position (CS:670-678).
        {"settings.controllers.step.faceBottom", B, false, H::FaceBottom},
        {"settings.controllers.step.faceRight", A, false, H::FaceRight},
        {"settings.controllers.step.faceLeft", Y, false, H::FaceLeft},
        {"settings.controllers.step.faceTop", X, false, H::FaceTop},
        {"settings.controllers.step.l", L, false, H::L},
        {"settings.controllers.step.r", R, false, H::R},
        // The triggers (v4 slots L2 and R2, with their analogue axes in 36 and 37). Asked when the pad has such a button or an axis for it.
        {"settings.controllers.step.l2", L2, false, H::TriggerLeft},
        {"settings.controllers.step.r2", R2, false, H::TriggerRight},
        {"settings.controllers.step.select", Select, false, H::Select},
        {"settings.controllers.step.stick1x", Stick1X, true, H::Stick1Horizontal},
        {"settings.controllers.step.stick1y", Stick1Y, true, H::Stick1Vertical},
        {"settings.controllers.step.stick2x", Stick2X, true, H::Stick2Horizontal},
        {"settings.controllers.step.stick2y", Stick2Y, true, H::Stick2Vertical},
        // The stick clicks (v4 slots L3 and R3). Asked only when the pad has that stick (stepAvailable).
        {"settings.controllers.step.l3", L3, false, H::Stick1Press},
        {"settings.controllers.step.r3", R3, false, H::Stick2Press},
        {"settings.controllers.step.menu", -1, false, H::Home},
        {"settings.controllers.step.menuOk", -2, false, H::None},
        {"settings.controllers.step.menuBack", -3, false, H::None},
    };
    return steps;
}

namespace {
const uint16_t kStickAxes[4] = {code::kAbsX, code::kAbsY, code::kAbsRX, code::kAbsRY};   // ABS_Z / ABS_RZ carry triggers
}

void MappingWizard::begin(const Slots &existing, const PadSnapshot &pad) {
    slots_ = existing;                 // read-modify-write: the wizard only changes the slots it asks for
    index_ = 0;
    answered_ = 0;
    startCode_ = 0;
    startHeldLast_ = false;
    startArmed_ = false;
    startHold_ = 0.0f;
    stepIdle_ = 0.0f;
    usedButtons_.clear();
    usedAxes_.clear();
    opening_ = true;
    primeButtons(pad);
}

void MappingWizard::confirmOpening(const PadSnapshot &pad) {
    opening_ = false;
    primeButtons(pad);   // the confirming press (still down for a few ms) must not answer step 0
}

namespace {
// How far an axis is pushed from its centre, as a share of the half-range: -1 .. 1 (0 for an axis the pad does not have).
float axisFraction(const AxisReading &a) {
    if (!a.present || a.maximum <= a.minimum) return 0.0f;
    const float half = float(a.maximum - a.minimum) / 2.0f;
    const float centre = float(a.minimum) + half;
    return (float(a.value) - centre) / half;
}
}  // namespace

void MappingWizard::primeButtons(const PadSnapshot &pad) {
    buttonBaselineHeld_.fill(false);
    for (int &e : hatBaselineEdge_) e = 0;
    if (!pad.connected) return;
    for (uint16_t k : candidateButtonCodes()) buttonBaselineHeld_[k] = pad.keys[k];
    for (int h = 0; h < 8; ++h) hatBaselineEdge_[h] = hatEdge(pad.hats[h]);
    for (int k = 0; k < 6; ++k) axisHeld_[k] = std::abs(axisFraction(pad.axes[k])) >= kAxisRearm;   // a lever held while the step began is not an answer
}

void MappingWizard::primeTriggers(const PadSnapshot &pad) {
    for (uint16_t k : {code::kAbsZ, code::kAbsRZ}) axisBaseline_[k] = pad.axes[k].value;
}

bool MappingWizard::movedTrigger(const PadSnapshot &pad, float minimum, int &axis, bool &negative, bool &centered) const {
    float best = 0.0f;
    axis = -1;
    for (uint16_t k : {code::kAbsZ, code::kAbsRZ}) {
        const AxisReading &a = pad.axes[k];
        if (!a.present || a.maximum <= a.minimum) continue;
        if (std::find(usedAxes_.begin(), usedAxes_.end(), k) != usedAxes_.end()) continue;
        const float range = float(a.maximum - a.minimum);
        const float moved = float(a.value - axisBaseline_[k]) / range;
        if (std::abs(moved) < minimum || std::abs(moved) <= best) continue;
        best = std::abs(moved);
        axis = int(k);
        negative = moved < 0.0f;
        centered = std::abs(float(axisBaseline_[k]) - (float(a.minimum) + range / 2.0f)) <= range / 4.0f;
    }
    return axis >= 0;
}

void MappingWizard::primeAxes(const PadSnapshot &pad) {
    for (uint16_t k : kStickAxes) axisBaseline_[k] = pad.axes[k].value;
}

bool MappingWizard::used(uint32_t c, bool exempt) const {
    if (exempt) return false;   // "Menu: OK" / "Menu: Back" may reuse any button (MiSTer's own wizard only locks earlier steps)
    return std::find(usedButtons_.begin(), usedButtons_.end(), c) != usedButtons_.end();
}

namespace {
bool axisUsable(const AxisReading &a) { return a.present && a.maximum > a.minimum; }
// True when one of the four D-pad slots was answered by a push of this axis (KEY_EMU + (axis << 1) + 0|1).
bool dpadOnAxis(const Slots &slots, uint16_t absCode) {
    for (int s : {DpadRight, DpadLeft, DpadDown, DpadUp}) {
        const uint32_t v = slots[size_t(s)];
        if (v >= code::kKeyEmu && ((v - code::kKeyEmu) >> 1) == absCode) return true;
    }
    return false;
}
// A stick needs both of its axes: stick 1 is ABS_X / ABS_Y, stick 2 ABS_RX / ABS_RY. And an axis pair that already answered the D-pad steps is the
// pad's D-pad (an arcade lever is four switches reported as two axes), not a stick: asking for it again would only wait. Steps that are not stick
// steps are always available.
bool stepAvailable(const WizardStep &s, const PadSnapshot &pad, const Slots &slots, const std::vector<uint16_t> &usedAxes) {
    if (s.slot == L2 || s.slot == R2) {   // a trigger: its button, or an axis of its own (ABS_Z / ABS_RZ) that no other answer took
        if (pad.reported[s.slot == L2 ? code::kBtnTL2 : code::kBtnTR2]) return true;
        for (uint16_t k : {code::kAbsZ, code::kAbsRZ})
            if (axisUsable(pad.axes[k]) && std::find(usedAxes.begin(), usedAxes.end(), k) == usedAxes.end() && !dpadOnAxis(slots, k)) return true;
        return false;
    }
    const bool click = s.slot == L3 || s.slot == R3;   // a stick's click needs the stick, nothing else
    if (!s.isAxis && !click) return true;
    const bool first = s.slot == Stick1X || s.slot == Stick1Y || s.slot == L3;
    if (first) return axisUsable(pad.axes[code::kAbsX]) && axisUsable(pad.axes[code::kAbsY]) &&
                      !dpadOnAxis(slots, code::kAbsX) && !dpadOnAxis(slots, code::kAbsY);
    return axisUsable(pad.axes[code::kAbsRX]) && axisUsable(pad.axes[code::kAbsRY]) &&
           !dpadOnAxis(slots, code::kAbsRX) && !dpadOnAxis(slots, code::kAbsRY);
}
}  // namespace

MappingWizard::Outcome MappingWizard::advance(const PadSnapshot &pad) {
    ++index_;
    stepIdle_ = 0.0f;
    startHeldLast_ = false;
    startHold_ = 0.0f;
    startArmed_ = false;
    // A stick step the pad has no axes for is not asked at all: waiting for a stick that does not exist cost a minute per step (the step's idle
    // limit), two minutes for the second stick of an arcade encoder that has none.
    while (index_ < count() && !stepAvailable(wizardSteps()[index_], pad, slots_, usedAxes_)) ++index_;
    if (index_ >= count()) return Outcome::Finished;
    if (wizardSteps()[index_].isAxis) primeAxes(pad);
    else primeButtons(pad);
    if (wizardSteps()[index_].slot == L2 || wizardSteps()[index_].slot == R2) primeTriggers(pad);
    return Outcome::Running;
}

MappingWizard::Outcome MappingWizard::assign(uint32_t c, const PadSnapshot &pad) {
    const WizardStep &s = wizardSteps()[index_];
    const bool exempt = s.slot == -2 || s.slot == -3;
    if (s.slot == -1) {
        // "Open the menu from inside a running game": mirrored into both halves of the combo (a single button).
        slots_[OsdComboPrimary] = c;
        slots_[OsdComboSecondary] = c;
    } else if (s.slot == -2) {
        setMenuOk(slots_, uint16_t(c));
    } else if (s.slot == -3) {
        setMenuBack(slots_, uint16_t(c));
    } else {
        slots_[size_t(s.slot)] = c;
    }
    if (s.slot == L2 || s.slot == R2) {
        // The trigger's analogue axis, when it moved while it was answered (as the Main's capture does); else none: an old value would be stale.
        const size_t axisSlot = s.slot == L2 ? TriggerAxisL2 : TriggerAxisR2;
        int axis = -1;
        bool negative = false, centered = false;
        slots_[axisSlot] = 0;
        if (movedTrigger(pad, kTriggerNote, axis, negative, centered)) {
            slots_[axisSlot] = uint32_t(axis) | kFlagAnalog | kFlagTrigger | (centered ? kFlagCentered : 0u) | (negative ? kFlagNegative : 0u);
            usedAxes_.push_back(uint16_t(axis));
        }
    }
    if (!exempt) usedButtons_.push_back(c);   // a control that answered a step cannot answer a later one
    ++answered_;
    return advance(pad);
}

MappingWizard::Outcome MappingWizard::capture(const PadSnapshot &pad) {
    if (!pad.connected) return Outcome::Aborted;
    const WizardStep &s = wizardSteps()[index_];

    if (s.isAxis) {
        int bestCode = -1;
        float bestFraction = 0.0f;
        for (uint16_t k : kStickAxes) {
            if (std::find(usedAxes_.begin(), usedAxes_.end(), k) != usedAxes_.end()) continue;
            const AxisReading &a = pad.axes[k];
            if (!a.present || a.maximum <= a.minimum) continue;
            const float halfRange = float(a.maximum - a.minimum) / 2.0f;
            if (halfRange <= 0.0f) continue;
            const float fraction = std::abs(float(a.value - axisBaseline_[k])) / halfRange;
            if (fraction > bestFraction) { bestFraction = fraction; bestCode = k; }
        }
        // A firm 75 % of the half-range: asking for a deliberate deflection tells the axes apart (CS:817-822).
        if (bestCode >= 0 && bestFraction > kAxisThreshold) {
            slots_[size_t(s.slot)] = axisSlotValue(uint16_t(bestCode));
            usedAxes_.push_back(uint16_t(bestCode));
            ++answered_;
            return advance(pad);
        }
        return Outcome::Running;
    }

    const bool exempt = s.slot == -2 || s.slot == -3;
    // Edge-triggered means: a control that was down when the step began is ignored only until it has been released.
    // Without this re-arming, the button that confirmed the opening page (Start, which that page accepts) could never
    // answer step 0, because it is still "held at the start" for ever.
    for (uint16_t k : candidateButtonCodes())
        if (!pad.keys[k]) buttonBaselineHeld_[k] = false;
    for (int h = 0; h < 8; ++h)
        if (hatEdge(pad.hats[h]) == 0) hatBaselineEdge_[h] = 0;
    for (uint16_t k : candidateButtonCodes()) {
        if (k == startCode_) continue;                 // reserved: press-to-skip, never an answer
        if (used(k, exempt)) continue;
        if (buttonBaselineHeld_[k]) continue;          // held when the step began: edge-triggered, never captured
        if (!pad.keys[k]) continue;
        return assign(k, pad);
    }

    // A trigger that is only an axis (an Xbox 360 pad: ABS_Z / ABS_RZ, no BTN_TL2): the button slot gets KEY_EMU + (axis << 1) + 1 for a push
    // towards the maximum (+ 0 towards the minimum), as the Main's own capture does, and the axis slot is filled in assign().
    if (s.slot == L2 || s.slot == R2) {
        int axis = -1;
        bool negative = false, centered = false;
        if (movedTrigger(pad, kTriggerAnswer, axis, negative, centered)) {
            const uint32_t c = code::kKeyEmu + (uint32_t(axis) << 1) + (negative ? 0u : 1u);
            if (!used(c, exempt)) return assign(c, pad);
        }
    }

    // A D-pad-only pad reports its D-pad as a hat axis: MiSTer's own capture code KEY_EMU + (hat << 1) + (max ? 1 : 0).
    // Deliberately not for step 0: Start must be a real key (Classic accepted a hat there, a defect: the code is above
    // KEY_MAX and cannot be read back as a key).
    if (index_ == 0) return Outcome::Running;
    for (int h = 0; h < 8; ++h) {
        const int edge = hatEdge(pad.hats[h]);
        if (edge == 0 || edge == hatBaselineEdge_[h]) continue;   // not a fresh deflection
        const uint32_t c = code::kKeyEmu + (uint32_t(code::kAbsHat0X + h) << 1) + uint32_t(edge == 2 ? 1 : 0);
        if (used(c, exempt)) continue;
        return assign(c, pad);
    }

    // A lever or stick that moves an axis instead of keys or a hat (an arcade encoder, ABS_X / ABS_Y with a digital 0..255 range): Main_MiSTer takes
    // any axis for a D-pad slot, as KEY_EMU + (axis << 1) + 0 for its minimum or + 1 for its maximum (input.cpp, the axis edge that its own wizard
    // turns into a key). Only the four D-pad steps, only a firm push, and only one axis at a time: a push to the right that also touches the up
    // switch answers nothing, however the lever is let go, until it has been back near the centre and pushed again, so the wrong direction is
    // never written. An axis that was off-centre when
    // the step began is ignored until it has been back near the centre.
    if (s.slot >= DpadRight && s.slot <= DpadUp) {
        int fired = -1, count = 0;
        bool positive = false;
        for (uint16_t k : kStickAxes) {
            const float f = axisFraction(pad.axes[k]);
            if (std::abs(f) < kAxisRearm) axisHeld_[k] = false;
            if (axisHeld_[k]) continue;
            if (std::abs(f) > kAxisThreshold) { fired = int(k); positive = f > 0.0f; ++count; }
        }
        if (count > 1) {   // a diagonal: neither axis answers, whichever one is let go first
            for (uint16_t k : kStickAxes)
                if (std::abs(axisFraction(pad.axes[k])) > kAxisThreshold) axisHeld_[k] = true;
        } else if (count == 1) {
            const uint32_t c = code::kKeyEmu + (uint32_t(fired) << 1) + uint32_t(positive ? 1 : 0);
            if (!used(c, exempt)) return assign(c, pad);
        }
    }
    return Outcome::Running;
}

MappingWizard::Outcome MappingWizard::update(float dt, bool present, const PadSnapshot &pad) {
    if (opening_) return Outcome::Running;
    if (index_ >= count()) return Outcome::Finished;            // every step answered: nothing left to capture
    if (!present) return Outcome::Aborted;                      // the pad itself disconnected mid-wizard

    if (index_ == 0) {
        // Start itself is still unknown: no hold, skip or timeout rule applies yet; plain capture, no way out but a press.
        const Outcome o = capture(pad);
        if (o == Outcome::Aborted) return o;
        if (index_ > 0) startCode_ = uint16_t(slots_[Start]);
        return o;
    }

    if (!pad.connected) return Outcome::Aborted;
    const bool held = startCode_ < PadSnapshot::kKeyCount && pad.keys[startCode_];

    if (!startArmed_) {
        // The press that ended the previous step may still be released: not a fresh tap on this one.
        if (held) return Outcome::Running;
        startArmed_ = true;
    }

    if (held) {
        startHold_ += dt;
        startHeldLast_ = true;
        if (startHold_ >= kAbortHoldSeconds) return Outcome::Aborted;
        return Outcome::Running;     // Start is down: a hold or a tap, wait and see
    }
    if (startHeldLast_) return advance(pad);   // held and released before 5 s: a tap, skip this button

    stepIdle_ += dt;
    if (stepIdle_ >= kStepIdleSeconds) return advance(pad);   // nothing for 15 seconds: skip
    return capture(pad);
}

}  // namespace controllers
}  // namespace patsgui
