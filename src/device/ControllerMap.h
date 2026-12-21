#pragma once

#include <cstdint>
#include <string>

// MiSTer's own default-mapping file format: `/media/fat/config/inputs/input_<idstr>_v4.map`
// (v4, upstream pull request 1405): 38 little-endian uint32 values, 152 bytes, fixed slots,
// optionally followed by a trailer (see Slots). This project writes v4 only. An existing
// `_v3.map` (32 slots, 128 bytes) is still read, as the Main does, and is taken over as the
// starting point. See docs/CONTROLLER.md, "The .map file", for the slot table and the reasoning
// behind each design choice below.
namespace ControllerMap {

enum Slot {
    DpadRight = 0,
    DpadLeft = 1,
    DpadDown = 2,
    DpadUp = 3,
    A = 4,
    B = 5,
    X = 6,
    Y = 7,
    L = 8,
    R = 9,
    Select = 10,
    Start = 11,
    MouseRight = 12,
    MouseLeft = 13,
    MouseDown = 14,
    MouseUp = 15,
    MouseButtonL = 16,
    MouseButtonR = 17,
    MouseButtonM = 18,
    MouseEmuToggle = 19,
    // 20–23 confirmed against Main_MiSTer/input.cpp's own mapping-capture state machine
    // (`SYS_BTN_OSD_KTGL`/`SYS_BTN_CNT_OK`/`SYS_BTN_CNT_ESC`/`SYS_BTN_MENU_FUNC`) and its own
    // three prompts for this area ("Menu", "Menu: OK", "Menu: Back" — menu.cpp) after an
    // earlier, wrong assumption here broke OSD confirm on real hardware. See docs/CONTROLLER.md,
    // "The .map file", for the full trace.
    OsdToggleKeyboard = 20,  // keyboard-session-only "open OSD" key; always 0 for a gamepad
    OsdComboPrimary = 21,    // "open OSD from inside a core": primary/first button
    OsdComboSecondary = 22,  // ...second button of a hold-combo; mirrors 21 for one button
    OsdPacked = 23,          // "OK"/"Back" *while the OSD is already open* — see setMenuOk/Back
    Stick1X = 24,
    Stick1Y = 25,
    Stick2X = 26,
    Stick2Y = 27,
    ActiveStickX = 28,
    ActiveStickY = 29,
    SpinnerX = 30,
    SpinnerY = 31,
    // New in v4: the shoulder triggers and stick clicks, and the analogue travel of the two triggers.
    L2 = 32,
    R2 = 33,
    L3 = 34,
    R3 = 35,
    TriggerAxisL2 = 36,
    TriggerAxisR2 = 37,
    kSlotCount = 38,        // v4
    kV3SlotCount = 32,      // the first slots, all a v3 file has
};

// A v4 file is 152 bytes, or 172 / 176 with a trailer that starts with one of these markers.
constexpr uint32_t kRightDirectionsMagic = 0x31584452u;   // trailer: magic + 4 direction codes
constexpr uint32_t kMisc1Magic = 0x32584452u;             // trailer: magic + 4 direction codes + the misc button
constexpr uint32_t kMaxKeyCode = 767;                     // KEY_MAX: a larger trailer code is invalid

// A whole file's worth of slots. Deliberately one fixed-size struct rather than 32 separate
// fields or a map: MiSTer's own reader/writer treats this as one atomic 128-byte unit (see
// docs/CONTROLLER.md), so a writer here has to construct — and a reader has to hand back — the
// entire thing as one unit too, never a single slot in isolation.
struct Slots {
    uint32_t values[kSlotCount] = {};
    // The optional trailer: the codes a pad with a digital right stick sends for its four directions, and the Misc (Share)
    // button. `trailerMagic` is 0 (no trailer), kRightDirectionsMagic or kMisc1Magic. Kept as read, so mapping the
    // buttons again never loses them.
    uint32_t trailerMagic = 0;
    uint32_t directions[4] = {};
    uint32_t misc1 = 0;
};

// An analogue-stick or spinner axis slot's encoding: `0x0002_0000 | absCode` (e.g. ABS_X=0,
// ABS_Y=1, ABS_RX=3, ABS_RY=4 — see <linux/input-event-codes.h>).
inline uint32_t axisSlotValue(uint16_t absCode) { return 0x00020000u | uint32_t(absCode); }

// index 23's two independent halves: which button confirms ("OK") or cancels ("Back") while
// the OSD is already open. Unlike every other slot, this one has no separate raw-code slot
// of its own to read back later — each half is packed in directly as it is captured, which
// is exactly how Main_MiSTer's own capture code builds it (input.cpp: `map[MENU_FUNC] = code
// & 0xFFFF` for OK, then `map[MENU_FUNC] = (code << 16) | map[MENU_FUNC]` for Back). Left at
// 0, either half falls back to this device's own regular A/B mapping (input.cpp again: `code
// == mmap[SYS_BTN_A]` is the fallback when the low half is unset) — so leaving this whole
// slot untouched is a *correct*, working default, not a placeholder.
inline void setMenuOk(Slots &slots, uint16_t code) {
    slots.values[OsdPacked] = (slots.values[OsdPacked] & 0xFFFF0000u) | uint32_t(code);
}
inline void setMenuBack(Slots &slots, uint16_t code) {
    slots.values[OsdPacked] = (slots.values[OsdPacked] & 0x0000FFFFu) | (uint32_t(code) << 16);
}

constexpr const char *kDefaultInputsDir = "/media/fat/config/inputs";

// `input_<idstr>_v4.map` under `inputsDir` — idstr is `ControllerId::idstr(...)`, with the unique hash when
// controller_unique_mapping applies to the pad.
std::string pathFor(const std::string &idstr, const std::string &inputsDir = kDefaultInputsDir);
// The v3 name the Main still reads when there is no v4 file.
std::string legacyPathFor(const std::string &idstr, const std::string &inputsDir = kDefaultInputsDir);

enum class Source { None, V4, V3 };

// Where the mapping for this idstr comes from, and `out` filled from it: the v4 file when it exists and is valid, else a
// v3 file (slots 32 and up stay 0, as the Main does it), else None (`out` all-zero: an unmapped pad, not an error).
Source readAny(const std::string &idstr, Slots &out, const std::string &inputsDir = kDefaultInputsDir);

// True when readAny() finds a mapping in either format.
bool read(const std::string &idstr, Slots &out, const std::string &inputsDir = kDefaultInputsDir);

// Always writes a whole v4 file (152 bytes, plus the trailer when `slots` has one) — see Slots above for why a partial update
// is not a safe operation for this format. Atomic (temp file + rename); deliberately no backup (see docs/CONTROLLER.md: not
// load-bearing for booting, and a missing/corrupt one already falls back to MiSTer's own built-in default per `load_map`).
// An existing v3 file is left in place: the Main reads v4 first.
bool write(const std::string &idstr, const Slots &slots,
          const std::string &inputsDir = kDefaultInputsDir);

} // namespace ControllerMap
