#pragma once

// The RetroAchievements hash of a ROM file: what identifies the game in RetroAchievements (the rcheevos rules per console). Reads the file, or the
// entry inside a zip ("<archive>.zip/<inner name>", the way MiSTer names an archived ROM), and returns the MD5 as 32 lower-case hex digits.
//
// Supported, because their rule is "the file, minus a known header": SNES (3, copier header of 512 bytes when size % 1024 == 512), NES (7, 16-byte iNES
// header and a 512-byte trainer), Mega Drive (1), Game Boy (4), Game Boy Color (6), Game Boy Advance (5), Master System (11), Game Gear (15), all by
// the whole file. PlayStation (12) from a .cue, .iso or .bin image: the boot program named in SYSTEM.CNF. Other disc systems, chd images, N64,
// Arcade and the rest are not supported here (they need rcheevos' own rules).

#include <string>

namespace RaGameHash {

// RetroAchievements' console id for a core of this project ("SNES", "Gameboy", ...) and a file name (the extension separates Game Boy from Color
// and Master System from Game Gear); 0 = no supported console. `rbfName` is the RA core name RaFiles::raCoreFor() gives.
int consoleFor(const std::string &raCoreName, const std::string &fileName);

// MD5 of `data` (RFC 1321), read in place (no copy of the message).
std::string md5(const std::string &data);
std::string md5(const char *data, size_t size);

// How many bytes at the start of the file the hash leaves out for this console (the header). False with `error` when the rule does not apply.
bool hashedSkip(int console, const std::string &file, size_t &skip, std::string &error);

// The bytes the hash covers for this console (header removed). False with `error` when the rule does not apply.
bool hashedBytes(int console, const std::string &file, std::string &out, std::string &error);

// Reads `path` (a plain file or "<zip>/<inner>") up to `limit` bytes. For a zip only its directory and the one entry are read, whatever the archive's size.
// False with `error` when it cannot be read or is larger.
bool readRom(const std::string &path, std::string &out, std::string &error, size_t limit = 48u * 1024u * 1024u);

// readRom + hashedBytes + md5.
bool hashRom(int console, const std::string &path, std::string &hash, std::string &error);

}  // namespace RaGameHash
