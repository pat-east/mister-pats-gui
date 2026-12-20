#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "IniEdit.h"
#include "Paths.h"

// The one small corner of `/media/fat/MiSTer.ini` this project's controller-management
// feature touches: the `deadzone=` line. Everything else in that file is read back verbatim
// and rewritten unchanged — see docs/CONTROLLER.md, "Writing MiSTer.ini safely", for why this is
// as conservative as it is: this file is what everything else this project's boot patch
// depends on, and it must never be allowed to end up broken.
namespace MisterIni {

constexpr const char *kDefaultPath = "/media/fat/MiSTer.ini";
constexpr const char *kDefaultBackupDir = MISTER_PAT_ROOT "/mister-ini-backups";
constexpr int kMaxBackups = 30;

// True and `value` set if a `deadzone=` line already exists for this exact vendor:product
// (see ControllerId::vidPid). False, `value` untouched, if MiSTer.ini is missing or has no
// matching line.
bool readDeadzone(uint32_t vidPid, int &value, const std::string &iniPath = kDefaultPath);

// Backs up MiSTer.ini (mandatory, see SafeFileWrite::backupBeforeWrite), then replaces the
// existing `deadzone=` line for this vidPid in place, or adds a new one if none matched —
// every other line, including comments, blank lines and other pads' `deadzone=` lines, is
// preserved byte for byte. Fails (returns false, MiSTer.ini untouched) if the backup itself
// could not be made, or if `iniPath` cannot be read at all.
bool writeDeadzone(uint32_t vidPid, int value, const std::string &iniPath = kDefaultPath,
                  const std::string &backupDir = kDefaultBackupDir);

// The active keys of the [MiSTer] section (IniEdit::read). False if the file cannot be read.
bool readValues(std::map<std::string, std::string> &values, const std::string &iniPath = kDefaultPath);

// Applies setting changes to the [MiSTer] section (IniEdit::apply for the rules: only the changed lines differ, `main` and `gui`
// are refused). Order of work: read, compute the new text, return at once if nothing would change (no backup, no write), back up
// (mandatory), write atomically, read the file back and check that every change is there and that `main` and `gui` are exactly
// as before; if the check fails the old content is written back. `previous` (optional) receives the content before the write, for a
// caller that keeps its own copy (the keep-or-undo step). On failure `error` says what went wrong in a sentence and the file is as it was.
bool writeChanges(const std::vector<IniEdit::Change> &changes, std::string &error, std::string *previous = nullptr,
                  const std::string &iniPath = kDefaultPath, const std::string &backupDir = kDefaultBackupDir);

// Replaces the whole file with `content` (the API's raw write). The same care as writeChanges: refused (file untouched) when the text is empty, over 256 KB, has a
// NUL byte, has no [MiSTer] section, or when `main` or `gui` of [MiSTer] differ from the file as it is (they start this GUI). Nothing is written when the text equals
// the file. Then: back up (mandatory), write atomically, read it back and compare; a mismatch puts the old file back. `previous` as for writeChanges.
bool writeContent(const std::string &content, std::string &error, std::string *previous = nullptr,
                  const std::string &iniPath = kDefaultPath, const std::string &backupDir = kDefaultBackupDir);

constexpr size_t kMaxContent = 256 * 1024;

} // namespace MisterIni
