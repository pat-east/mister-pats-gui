#pragma once

// The characters a physical keyboard types while an on-screen keyboard is open (a search, a password). Pure: an evdev key code and
// whether Shift is held in, one printable ASCII character (or 0) out, so it is tested on the host (tests/key_text_test.cpp).
//
// A US layout: evdev reports the key's place on the board, not what it is labelled, and this GUI has no key map of the kernel. A
// keyboard with another layout types the US character of each key (a German board gives "y" for the key labelled Z).

#include <cstdint>

namespace keytext {

// linux/input-event-codes.h values, spelled out so the table is readable without the kernel header (and compiles on the host).
inline char keyChar(unsigned code, bool shift) {
    // Row by row: the rows of a US keyboard are not consecutive in evdev's numbering.
    static const char kQwertyRow[] = "qwertyuiop";   // KEY_Q (16) .. KEY_P (25)
    static const char kHomeRow[] = "asdfghjkl";      // KEY_A (30) .. KEY_L (38)
    static const char kBottomRow[] = "zxcvbnm";      // KEY_Z (44) .. KEY_M (50)
    auto letter = [&](char c) { return shift ? char(c - 'a' + 'A') : c; };

    if (code >= 16 && code <= 25) return letter(kQwertyRow[code - 16]);
    if (code >= 30 && code <= 38) return letter(kHomeRow[code - 30]);
    if (code >= 44 && code <= 50) return letter(kBottomRow[code - 44]);

    if (code >= 2 && code <= 11) {                   // KEY_1 .. KEY_9, KEY_0
        static const char kDigits[] = "1234567890";
        static const char kShifted[] = "!@#$%^&*()";
        return shift ? kShifted[code - 2] : kDigits[code - 2];
    }
    if (code >= 71 && code <= 83) {                  // the keypad: 7 8 9 - 4 5 6 + 1 2 3 0 .
        static const char kPad[] = "789-456+1230.";
        return kPad[code - 71];
    }
    switch (code) {
        case 57:  return ' ';                        // KEY_SPACE
        case 12:  return shift ? '_' : '-';          // KEY_MINUS
        case 13:  return shift ? '+' : '=';          // KEY_EQUAL
        case 26:  return shift ? '{' : '[';          // KEY_LEFTBRACE
        case 27:  return shift ? '}' : ']';          // KEY_RIGHTBRACE
        case 39:  return shift ? ':' : ';';          // KEY_SEMICOLON
        case 40:  return shift ? '"' : '\'';         // KEY_APOSTROPHE
        case 41:  return shift ? '~' : '`';          // KEY_GRAVE
        case 43:  return shift ? '|' : '\\';         // KEY_BACKSLASH
        case 51:  return shift ? '<' : ',';          // KEY_COMMA
        case 52:  return shift ? '>' : '.';          // KEY_DOT
        case 53:  return shift ? '?' : '/';          // KEY_SLASH
        case 55:  return '*';                        // KEY_KPASTERISK
        case 98:  return '/';                        // KEY_KPSLASH
        default:  return 0;
    }
}

}  // namespace keytext
