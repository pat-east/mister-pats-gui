#pragma once

// The library read endpoints: /systems, /systems/{id}, /systems/{id}/games, /games, /games/{uid}, /games/{uid}/artworks/..., /games/{systemId}/{gameId} (docs/openapi.yaml, tag Library).
// Ids are opaque. A system's id is its name as a lower-case slug. While the database is in use a game's id is "g" and the database's id of
// the game, a version's id "v" and the ROM id of its file (size and CRC32): neither depends on a name or a folder. Without it they are "g"
// and "v" and 12 hex digits of a hash of the path, which a call still accepts. No file path leaves the device.
// A game's uid is the one id that names it without a system: its system's id, a dot and its game id ("snes.g1a2b3c4d5e6f").

#include <map>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "api/ApiCore.h"
#include "api/JsonWriter.h"
#include "api/LibrarySource.h"

namespace api {

std::string systemIdOf(const std::string &name);
// The system's name as the screens show it, in the first region of the settings' order. The id stays the catalog's.
std::string shownSystemName(const std::string &name);
std::string gameIdOf(const std::string &path);
std::string versionIdOf(const std::string &path);
// A ROM version with an MSU-1 patch: it starts before any other version of its game (ApiPlay.cpp).
bool isMsuVersion(const std::string &text);
std::string gameUidOf(const std::string &systemName, const std::string &path);
// Whether a call's id means this path: the id above, or the path's hash.
bool isGameId(const std::string &path, const std::string &id);
// The id of the database entry behind a file (the curation routes), empty without the database.
std::string entryIdOf(const std::string &path);
bool isVersionId(const std::string &path, const std::string &id);
// What the database says a file is: its game's id and its ROM id, either empty when not known. Set once by the program that has it.
// `former`: the ids of games that were merged into the file's game (docs/CURATION.md); they still name it.
struct FileIds { std::string game, rom; std::vector<std::string> former{}; };
void setIdSource(std::function<FileIds(const std::string &path)> source);

constexpr long kSearchCap = 500;

// One game as the list calls write it (the answer of a rename).
void writeGameJson(JsonWriter &j, const LibSystem &system, const LibGame &game, const std::set<std::string> &favorites);

// GET /library: sizes per system and the running jobs (what the status says about them).
Response libraryOverview(LibrarySource &source, bool scanRunning);

// Two answers only the rest of the service has. Each returns false with the problem in `error`.
struct LibraryHooks {
    // The arcade check's verdicts, as the .mra paths that might work and those that do not (the GUI holds them; none before the user ran the check).
    std::function<bool(std::set<std::string> &working, std::set<std::string> &broken, Response &error)> arcade;
    // The game files and the system names of one playlist.
    std::function<bool(const std::string &id, std::set<std::string> &paths, std::set<std::string> &systems, Response &error)> playlist;
};

// True when the path is one of the library routes (the answer is then in `out`).
bool libraryRoute(LibrarySource &source, const Request &request, Response &out, const LibraryHooks *hooks = nullptr);

}  // namespace api
