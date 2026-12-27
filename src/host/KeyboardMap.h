#pragma once
// What the keys of a physical keyboard mean as pad buttons while no on-screen keyboard is open (Settings -> Help -> Keyboard shows
// the same table). Pure, with plain evdev codes, so tests/keyboard_map_test.cpp checks it on the host.
//
//   A, Space            A (confirm)            Esc, B              B (back)
//   Return              Start                  X                   X
//   Y, Z                Y                      Ctrl+Left / Right   L1 / R1 (switch tab)
//   Shift (alone)       Select                 Shift+Return        Start + Select (return to the MiSTer menu)
//   arrow keys          the D-pad              1 .. 9, F1 .. F9    the n-th tab of the row that is shown
// The older shortcuts (Backspace, F, V, S, Q, Page up/down, Tab, comma, dot, Home) stay as they were.

#include <cstdint>

namespace keymap {

enum class Role { None, Confirm, Back, Start, X, Y, L1, R1 };

namespace code {
constexpr uint16_t kEsc = 1, kLeftCtrl = 29, kLeftShift = 42, kRightShift = 54, kRightCtrl = 97, kEnter = 28, kKpEnter = 96;
constexpr uint16_t kA = 30, kB = 48, kX = 45, kY = 21, kZ = 44, kSpace = 57, kLeft = 105, kRight = 106;
}  // namespace code

// 1..9 for the number keys (KEY_1 = 2 .. KEY_9 = 10) and F1..F9 (59 .. 67), else 0: the tab with that number in the row that is shown.
inline int tabNumberOf(uint16_t c) {
    if (c >= 2 && c <= 10) return c - 1;
    if (c >= 59 && c <= 67) return c - 58;
    return 0;
}

inline bool isCtrl(uint16_t c) { return c == code::kLeftCtrl || c == code::kRightCtrl; }
inline bool isShift(uint16_t c) { return c == code::kLeftShift || c == code::kRightShift; }

// `ctrlArrows`: Ctrl is held and the key goes down. Only a press turns an arrow into L1 / R1, so the release of an arrow that went down
// without Ctrl still reaches the cursor movement. Every other role is the same for a press and a release.
inline Role roleOf(uint16_t c, bool ctrlArrows) {
    if (ctrlArrows) {
        if (c == code::kLeft) return Role::L1;
        if (c == code::kRight) return Role::R1;
    }
    switch (c) {
    case code::kA: case code::kSpace: return Role::Confirm;
    case code::kB: case code::kEsc: return Role::Back;
    case code::kEnter: case code::kKpEnter: return Role::Start;
    case code::kX: return Role::X;
    case code::kY: case code::kZ: return Role::Y;
    default: return Role::None;
    }
}

}  // namespace keymap
