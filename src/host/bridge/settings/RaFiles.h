#pragma once

// The files of the RetroAchievements adapter, as pure text and small file operations (so tests can run them on the host).
//
//   /media/fat/retroachievements.cfg                         read by the RA Main binary (odelot's fork): username=, password=
//                                                            and its other options. We only ever change those two lines.
//   /media/fat/mister-pat/retroachievements/account.txt      what the last successful sign-in told us (user, points)
//   With the database in use it holds the login, account.txt, api-key.txt and profile.json; the files are then only taken over from.
//   /media/fat/mister-pat/retroachievements/cores.tsv        the installed RA cores: name, release tag, sha256, bytes
//   /media/fat/mister-pat/retroachievements/cores/<N>.rbf    the RA cores themselves
//
// The config file is not ours alone: the RA Main reads it and the owner may edit it by hand, so every write keeps all other lines as
// they are and goes through SafeFileWrite::atomicWrite. Its permissions do not protect the password on the FAT/exFAT card: anyone with
// SSH or FTP access to the MiSTer can read it. The GUI never logs it.

#include <string>
#include <vector>

#include "Paths.h"

namespace RaFiles {

struct Paths {
    std::string config = "/media/fat/retroachievements.cfg";
    std::string directory = MISTER_PAT_ROOT "/retroachievements";
    std::string account = MISTER_PAT_ROOT "/retroachievements/account.txt";
    std::string manifest = MISTER_PAT_ROOT "/retroachievements/cores.tsv";
    std::string apiKey = MISTER_PAT_ROOT "/retroachievements/api-key.txt";        // the Web API key, one line
    std::string profileCache = MISTER_PAT_ROOT "/retroachievements/profile.json";   // "fetched=<epoch>" line, then the last API_GetUserSummary answer
    std::string coresDirectory = MISTER_PAT_ROOT "/retroachievements/cores";
};

// ---- Which RetroAchievements core replaces a system's core
// `core` is the path the system names ("_Console/SNES", "_Console/TGFX16"). Returns the name of odelot's RA core for it ("SNES",
// "TurboGrafx16"; the file is <name>.rbf) or "" when the system has none. Atari 2600 is left out: odelot runs it inside the Atari7800 core.
std::string raCoreFor(const std::string &core);

// ---- Looking into a program
// True when the file contains `needle` (read in chunks; a match across a chunk boundary is found). Used to tell the RA Main from the plain one.
bool fileContains(const std::string &path, const std::string &needle);

// ---- The config file
struct Credentials { std::string user, password; };
Credentials parseCredentials(const std::string &text);   // the RA Main's rules: key=value, # comments, key case-insensitive, value to end of line
// `text` with `username=` and `password=` set (an existing line is replaced in place, a missing one is appended). A value with a line
// break is refused (false): it would end the line and inject another option.
bool applyCredentials(const std::string &text, const std::string &user, const std::string &password, std::string &out, std::string &error);
// What the RA Main cannot read back as typed: a password that starts with a space or a tab (it trims leading blanks).
bool passwordUsable(const std::string &password, std::string &error);
bool loadCredentials(const Paths &paths, Credentials &out);
// One option of the config file ("hardcore=1"): the value of `key` (case-insensitive), or `fallback` when the line is missing.
std::string optionValue(const std::string &text, const std::string &key, const std::string &fallback);
// `text` with `key=value` set the same way as the credentials (the line is replaced in place, a missing one is appended, every other line stays).
bool applyOption(const std::string &text, const std::string &key, const std::string &value, std::string &out, std::string &error);
std::string loadOption(const Paths &paths, const std::string &key, const std::string &fallback);
bool saveOption(const Paths &paths, const std::string &key, const std::string &value, std::string &error);
bool writeCredentialFile(const Paths &paths, const std::string &user, const std::string &password, std::string &error);   // the config file only
// Whether the login, the account and the saved profile of these paths are in the database (docs/DATABASE.md).
bool inDatabase(const Paths &paths);
bool saveCredentials(const Paths &paths, const std::string &user, const std::string &password, std::string &error);

// ---- The Web API key and the saved profile answer
bool keyUsable(const std::string &key);   // letters and digits, 8..64 (RA keys are 32)
std::string loadApiKey(const Paths &paths);
bool saveApiKey(const Paths &paths, const std::string &key, std::string &error);   // empty removes the key and the saved answer
bool loadStamped(const std::string &path, long long &fetchedAt, std::string &text);   // a file of "fetched=<epoch>\n" and the saved answer
bool saveStamped(const std::string &path, long long fetchedAt, const std::string &text, std::string &error);
// The full achievement set of one game (API_GetGameInfoAndUserProgress), kept per account and game id so the Profile page shows it at once, also
// after a restart and without the network: <directory>/games/<user>-<id>.json, "fetched=<epoch>" line first (loadStamped / saveStamped). The user
// name is reduced to letters, digits, "_" and "-". At most `keep` files stay (the oldest go), so the folder cannot grow without bounds.
std::string gameCachePath(const Paths &paths, const std::string &user, long long gameId);
void pruneGameCache(const Paths &paths, size_t keep);
// Which RetroAchievements game a ROM file is (<directory>/game-ids.tsv, at most 500 lines, written only for a new one), so that the saved set can be
// served without reading the ROM. 0: not looked up yet.
void rememberGame(const Paths &paths, const std::string &romPath, long long gameId);
long long rememberedGame(const Paths &paths, const std::string &path);
bool loadProfileCache(const Paths &paths, long long &fetchedAt, std::string &json);
bool saveProfileCache(const Paths &paths, long long fetchedAt, const std::string &json, std::string &error);

// ---- The remembered sign-in
struct AccountRecord { std::string user; long long score = -1, softcoreScore = -1; };
AccountRecord parseAccount(const std::string &text);
std::string formatAccount(const AccountRecord &record);
bool loadAccount(const Paths &paths, AccountRecord &out);
bool saveAccount(const Paths &paths, const AccountRecord &record, std::string &error);
void forgetAccount(const Paths &paths);

// ---- The installed cores
struct InstalledCore { std::string name, tag, sha256; unsigned long long bytes = 0; };
std::vector<InstalledCore> parseManifest(const std::string &text);
std::string formatManifest(const std::vector<InstalledCore> &cores);
std::vector<InstalledCore> loadManifest(const Paths &paths);
bool saveManifest(const Paths &paths, const std::vector<InstalledCore> &cores, std::string &error);

}  // namespace RaFiles
