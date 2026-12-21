#pragma once

// The state machines of Classic's ControllersScreen without any drawing: the input test's activity detection and
// timers, the mapping wizard's steps, capture rules and timers, and the .map slot encoding. Pure logic over the
// service's PadSnapshot, so it is tested on the host with scripted snapshots. Classic source: src/legacy/ControllersScreen.cpp
// (anyInputActive, updateInputTest, beginWizard, captureWizardStep, updateWizard, advanceWizardStep, hatEdge,
// primeButtonBaseline, primeAxisBaseline) and src/device/ControllerMap.h (slots, axisSlotValue, setMenuOk/Back).

#include <array>
#include <bitset>
#include <cstdint>
#include <vector>

#include "app/settings/ControllersService.h"

namespace patsgui {
namespace controllers {

using Slots = std::array<uint32_t, 38>;

// evdev codes (linux/input-event-codes.h); src/app/ includes no kernel headers.
namespace code {
constexpr uint16_t kBtnTrigger = 0x120, kBtnThumbR = 0x13e;                 // the joystick/gamepad key range Classic scans
constexpr uint16_t kBtnSouth = 0x130, kBtnEast = 0x131, kBtnNorth = 0x133, kBtnWest = 0x134;
constexpr uint16_t kBtnTL = 0x136, kBtnTR = 0x137, kBtnTL2 = 0x138, kBtnTR2 = 0x139;
constexpr uint16_t kBtnSelect = 0x13a, kBtnStart = 0x13b, kBtnMode = 0x13c, kBtnThumbL = 0x13d;
constexpr uint16_t kBtnDpadUp = 0x220, kBtnDpadDown = 0x221, kBtnDpadLeft = 0x222, kBtnDpadRight = 0x223;
constexpr uint16_t kAbsX = 0, kAbsY = 1, kAbsZ = 2, kAbsRX = 3, kAbsRY = 4, kAbsRZ = 5;
constexpr uint16_t kAbsHat0X = 0x10;                                        // ABS_HAT0X .. ABS_HAT3Y = 0x10 .. 0x17
constexpr uint32_t kKeyMax = 0x2ff;
constexpr uint32_t kKeyEmu = kKeyMax + 1;                                   // Main_MiSTer input.h: KEY_EMU
}  // namespace code

// ControllerMap::Slot
enum Slot {
    DpadRight = 0, DpadLeft = 1, DpadDown = 2, DpadUp = 3, A = 4, B = 5, X = 6, Y = 7, L = 8, R = 9, Select = 10, Start = 11,
    OsdComboPrimary = 21, OsdComboSecondary = 22, OsdPacked = 23, Stick1X = 24, Stick1Y = 25, Stick2X = 26, Stick2Y = 27,
    // v4: the triggers (digital code, and the analogue axis in the next group) and the stick clicks.
    L2 = 32, R2 = 33, L3 = 34, R3 = 35, TriggerAxisL2 = 36, TriggerAxisR2 = 37,
};

// `0x00020000 | absCode` (ControllerMap::axisSlotValue). A trigger axis (slots 36, 37) adds MAP_FLAG_TRIGGER and, as the Main's own capture
// decides, CENTERED (the trigger rests near the middle of its range) and NEGATIVE (it is pressed towards the minimum).
constexpr uint32_t kFlagAnalog = 0x00020000u, kFlagTrigger = 0x00040000u, kFlagCentered = 0x00080000u, kFlagNegative = 0x00100000u;
inline uint32_t axisSlotValue(uint16_t absCode) { return 0x00020000u | uint32_t(absCode); }
// Slot 23: the low half is "OK", the high half "Back" (ControllerMap::setMenuOk / setMenuBack).
inline void setMenuOk(Slots &s, uint16_t c) { s[OsdPacked] = (s[OsdPacked] & 0xFFFF0000u) | uint32_t(c); }
inline void setMenuBack(Slots &s, uint16_t c) { s[OsdPacked] = (s[OsdPacked] & 0x0000FFFFu) | (uint32_t(c) << 16); }

// Every key code the wizard answers with: 0x120..0x13e, then the four digital D-pad keys (candidateButtonCodes).
const std::vector<uint16_t> &candidateButtonCodes();

// The kernel's name of a button code ("BTN_TL"), or the code in hex when it has none we know ("0x12c").
std::string rawCodeName(uint16_t evdevCode);
std::string rawCodeHex(uint16_t evdevCode);                  // "0x136"

// The buttons a pad reports at all, as runs of consecutive codes (0x130-0x139, then the D-pad keys 0x220-0x223).
struct CodeRange { uint16_t first = 0, last = 0; };
std::vector<CodeRange> reportedRanges(const PadSnapshot &pad);

// A hat axis' digital direction: 0 centred (or not a hat), 1 at its minimum, 2 at its maximum; a hat has the range
// -1..1 or 0..2 (ControllersScreen::hatEdge, mirroring Main_MiSTer's input.cpp).
int hatEdge(const AxisReading &hat);

// ---------------------------------------------------------------------------------------------------- input test

// ControllersScreen::enterInputTest / anyInputActive / updateInputTest.
class InputTestLogic {
public:
    enum class Outcome { Running, Exit, Disconnected };
    // The countdown "No input — leaving in Ns" shows from the first moment nothing is pressed: the user gets feedback at once.
    static constexpr float kHoldSeconds = 5.0f, kIdleSeconds = 30.0f;

    void begin(const PadSnapshot &pad);                       // the rest baselines of the six axes, timers 0
    Outcome update(float dt, const PadSnapshot &pad);         // call once per frame
    float startHold() const { return startHold_; }            // seconds Start has been held (0 when not)
    float idle() const { return idle_; }                      // seconds without any input

private:
    bool anyActive(const PadSnapshot &pad);
    float startHold_ = 0.0f, idle_ = 0.0f;
    float baseline_[6] = {};
};

// The presses the input test lists on its right side, newest first: the raw code of every button that went down and the
// seconds since the test opened. Only keys (the codes a report about an odd pad needs); a button held when the test opens
// is not a press.
class PressHistory {
public:
    static constexpr size_t kMax = 24;
    struct Entry { float seconds = 0.0f; uint16_t code = 0; };

    void begin(const PadSnapshot &pad);                       // clears the list and the clock; what is held now is not a press
    bool update(float dt, const PadSnapshot &pad);            // once per frame; true when a press was added
    const std::vector<Entry> &entries() const { return entries_; }   // newest first

private:
    float seconds_ = 0.0f;
    std::bitset<PadSnapshot::kKeyCount> held_;
    std::vector<Entry> entries_;
};

// The Konami code on the input test: Up Up Down Down Left Right Left Right B A. A hidden switch (developer mode); the logic
// is pure so a scripted snapshot sequence tests it. A press counts once (an edge); any other button, or a wrong direction,
// starts over (an Up that breaks the run is the first Up of the next one).
class KonamiCode {
public:
    bool update(const PadSnapshot &pad);   // once per frame; true in the frame the last button went down
    void reset() { position_ = 0; previous_ = 0; }

private:
    size_t position_ = 0;
    int previous_ = 0;   // the token held last frame (0 none), so a held button counts once
};

// ---------------------------------------------------------------------------------------------------- wizard

// Which part of the pad diagram lights up for a step (ControllersScreen::PadHighlight).
enum class PadHighlight {
    None, DpadUp, DpadDown, DpadLeft, DpadRight, FaceTop, FaceBottom, FaceLeft, FaceRight, L, R, Select, Start, Home,
    Stick1Horizontal, Stick1Vertical, Stick2Horizontal, Stick2Vertical, Stick1Press, Stick2Press, TriggerLeft, TriggerRight,
};

struct WizardStep {
    const char *labelKey;       // catalog key of the label ("settings.controllers.step.start")
    int slot;                   // Slot; -1 the OSD-open combo (21 and 22), -2 / -3 the two halves of slot 23
    bool isAxis;
    PadHighlight highlight;
};

// The 23 steps (Classic's 19 and L2, R2, L3, R3), in Classic's order. Prompts use Xbox positions; the slots are the SNES-position slots.
const std::vector<WizardStep> &wizardSteps();

class MappingWizard {
public:
    enum class Outcome { Running, Finished, Aborted };
    static constexpr float kAbortHoldSeconds = 5.0f, kStepIdleSeconds = 15.0f;
    static constexpr float kAxisThreshold = 0.75f;
    // A trigger axis answers when it has left its resting value by this share of its whole range (the Main's own capture uses a fifth); a
    // button that answers a trigger step also takes the axis if it has moved by the smaller share.
    static constexpr float kTriggerAnswer = 0.4f, kTriggerNote = 0.15f;
    static constexpr float kAxisRearm = 0.25f;   // an axis is armed again once it is back within a quarter of the half-range of its centre

    // beginWizard(): `existing` is the device's .map file (all zero when there is none: read-modify-write), the opening
    // screen is showing, nothing is captured.
    void begin(const Slots &existing, const PadSnapshot &pad);
    bool opening() const { return opening_; }
    // Classic's Confirm on the opening screen: capturing starts; the press that confirmed must not answer step 0.
    void confirmOpening(const PadSnapshot &pad);
    // True from confirmOpening() until the wizard ends: the host must not translate the pad into Actions
    // (ControllersScreen::wantsRawInput()). `present` = the device is still listed (Input::listDevices()).
    Outcome update(float dt, bool present, const PadSnapshot &pad);

    size_t index() const { return index_; }
    size_t count() const { return wizardSteps().size(); }
    const WizardStep &step() const { return wizardSteps()[index_ < count() ? index_ : count() - 1]; }
    const Slots &slots() const { return slots_; }
    float stepIdle() const { return stepIdle_; }
    bool startHeld() const { return startHeldLast_; }          // Start is down in this step (the hold bar shows)
    float startHold() const { return startHold_; }
    size_t answered() const { return answered_; }              // steps answered by a press or a deflection (the rest were skipped)

private:
    Outcome advance(const PadSnapshot &pad);
    Outcome capture(const PadSnapshot &pad);
    void primeButtons(const PadSnapshot &pad);
    void primeAxes(const PadSnapshot &pad);
    void primeTriggers(const PadSnapshot &pad);
    // The trigger axis (ABS_Z / ABS_RZ, not used by another answer) that moved furthest from its resting value by at least `minimum` of its range.
    bool movedTrigger(const PadSnapshot &pad, float minimum, int &axis, bool &negative, bool &centered) const;
    Outcome assign(uint32_t code, const PadSnapshot &pad);
    bool used(uint32_t code, bool exempt) const;

    bool opening_ = true;
    size_t index_ = 0;
    size_t answered_ = 0;
    Slots slots_{};
    uint16_t startCode_ = 0;
    bool startHeldLast_ = false, startArmed_ = false;
    float startHold_ = 0.0f, stepIdle_ = 0.0f;
    int32_t axisBaseline_[6] = {};
    std::array<bool, PadSnapshot::kKeyCount> buttonBaselineHeld_{};
    int hatBaselineEdge_[8] = {};
    bool axisHeld_[6] = {};   // off-centre when the step began (or since): ignored for a D-pad answer until it was back near the centre
    std::vector<uint32_t> usedButtons_;
    std::vector<uint16_t> usedAxes_;
};

}  // namespace controllers
}  // namespace patsgui
