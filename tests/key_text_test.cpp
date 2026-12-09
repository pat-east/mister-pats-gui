// Host-side checks for src/host/KeyText.h: the characters a physical keyboard types into an on-screen keyboard.
// Build and run:  make -C tests

#include <cstdio>

#include "../src/host/KeyText.h"

namespace {
int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
}  // namespace

int main() {
    using keytext::keyChar;
    // evdev codes: KEY_Q 16 .. KEY_P 25, KEY_A 30 .. KEY_L 38, KEY_Z 44 .. KEY_M 50
    check(keyChar(16, false) == 'q' && keyChar(25, false) == 'p', "the top row is q .. p");
    check(keyChar(30, false) == 'a' && keyChar(38, false) == 'l', "the home row is a .. l");
    check(keyChar(44, false) == 'z' && keyChar(50, false) == 'm', "the bottom row is z .. m");
    check(keyChar(16, true) == 'Q' && keyChar(44, true) == 'Z', "Shift makes a letter a capital");
    check(keyChar(2, false) == '1' && keyChar(11, false) == '0', "KEY_1 .. KEY_0 are the digits");
    check(keyChar(2, true) == '!' && keyChar(11, true) == ')', "Shift on a digit gives its symbol");
    check(keyChar(57, false) == ' ', "Space");
    check(keyChar(12, false) == '-' && keyChar(12, true) == '_', "minus and underscore");
    check(keyChar(51, false) == ',' && keyChar(52, false) == '.' && keyChar(53, false) == '/', "comma, dot, slash");
    check(keyChar(83, false) == '.' && keyChar(82, false) == '0' && keyChar(71, false) == '7', "the keypad");
    check(keyChar(1, false) == 0, "Escape types nothing");
    check(keyChar(28, false) == 0 && keyChar(14, false) == 0, "Enter and Backspace type nothing (the host handles them)");
    check(keyChar(103, false) == 0 && keyChar(272, false) == 0, "arrows and pad buttons type nothing");
    // every letter once: 26 distinct lower-case letters
    bool seen[26] = {};
    for (unsigned code = 0; code < 128; ++code) {
        const char c = keyChar(code, false);
        if (c >= 'a' && c <= 'z') seen[c - 'a'] = true;
    }
    int letters = 0;
    for (bool b : seen) letters += b ? 1 : 0;
    check(letters == 26, "all 26 letters are typeable");
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
