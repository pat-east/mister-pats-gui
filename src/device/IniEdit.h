#pragma once

#include <map>
#include <string>
#include <vector>

// Text-only editing of one section of MiSTer.ini (no file access, so it can be tested on any host). The file layer
// that backs up, writes atomically and verifies is MisterIni::writeChanges (MisterIni.h).
//
// The rules (the owner's: the file must never end up broken, and everything that is not ours stays byte for byte):
//   - Only lines inside the requested section ("[MiSTer]") are looked at; other sections ([Saturn], ...) are never touched.
//   - Setting a key replaces the value of its last active line and keeps the spacing around "=" and any inline comment
//     ("vscale_mode=0   ; fit the screen"). If there is no active line, the last commented-out line of that key
//     (";key=...", "#key=...") is switched on. If there is none, a new line is added at the end of the section.
//   - Unsetting a key comments its active lines out with ";" (the value stays readable), it never writes the default.
//   - Line endings (LF or CRLF), a missing final newline, blank lines and comments are kept as they were.
//   - The keys `main` and `gui` start this GUI; they can never be changed here (isProtectedKey).
namespace IniEdit {

struct Change {
    std::string key;
    bool unset = false;   // true: comment the key out (back to MiSTer's own default); `value` is ignored
    std::string value;    // the new value, as it is written after "="
    std::string section;  // the section this change belongs to; empty = the `section` argument of apply() ("MiSTer")
};

// Keys that decide which program and GUI MiSTer starts. Refused by apply().
bool isProtectedKey(const std::string &key);
// Lower-case letters, digits and "_" only, not empty ("video_mode", "player_1_controller").
bool validKey(const std::string &key);
// Not empty, no line break, no ";" or "#" (they would start a comment), no leading or trailing blank.
bool validValue(const std::string &value);

// The active "key=value" lines of the section: key -> value of the last active line (MiSTer takes the last one).
std::map<std::string, std::string> read(const std::string &content, const std::string &section = "MiSTer");

// The names of the sections the file has, in file order, without duplicates ("MiSTer", "SNES", ...).
std::vector<std::string> sections(const std::string &content);
// Not empty, no "]", no line break, no leading or trailing blank.
bool validSection(const std::string &name);

// Applies the changes in order to `content` and returns the new text in `out`. False with `error` set (and `out` untouched)
// for a protected or invalid key, an invalid value, or a file without the [MiSTer] section. A change for another section (a core:
// "[SNES]") adds the section at the end of the file when it is not there yet (an unset change does not).
bool apply(const std::string &content, const std::vector<Change> &changes, std::string &out, std::string &error,
           const std::string &section = "MiSTer");

}  // namespace IniEdit
