// Host-side checks for src/host/KeyboardMap.h: which pad button a key of a physical keyboard stands for.
// Build and run:  make -C tests

#include <cstdio>

#include "../src/host/KeyboardMap.h"

namespace {
int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
}  // namespace

int main() {
    using namespace keymap;
    using namespace keymap::code;
    check(roleOf(kA, false) == Role::Confirm && roleOf(kSpace, false) == Role::Confirm, "A and Space are A");
    check(roleOf(kB, false) == Role::Back && roleOf(kEsc, false) == Role::Back, "B and Escape are B");
    check(roleOf(kEnter, false) == Role::Start && roleOf(kKpEnter, false) == Role::Start, "Return (and the keypad's) is Start");
    check(roleOf(kX, false) == Role::X, "X is X");
    check(roleOf(kY, false) == Role::Y && roleOf(kZ, false) == Role::Y, "Y and Z are Y");
    check(roleOf(kLeft, false) == Role::None && roleOf(kRight, false) == Role::None, "the arrows alone stay the D-pad");
    check(roleOf(kLeft, true) == Role::L1 && roleOf(kRight, true) == Role::R1, "Ctrl + Left / Right are L1 / R1");
    check(roleOf(kA, true) == Role::Confirm, "Ctrl does not change the letters");
    check(isCtrl(kLeftCtrl) && isCtrl(kRightCtrl) && !isCtrl(kLeftShift), "both Ctrl keys are Ctrl");
    check(isShift(kLeftShift) && isShift(kRightShift) && !isShift(kLeftCtrl), "both Shift keys are Shift");
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
