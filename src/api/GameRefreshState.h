#pragma once

// Where "refresh one game" (docs/API.md, "Curation") stands: the GUI, which does the work, writes it to the service's state directory, so the
// service answers for it also while a game runs. One file per game, gone with a restart of the MiSTer:
//   refresh-<entryId>   line 1: the process id of the GUI that writes it, line 2: the answer body (JSON)

#include <string>

namespace api {

void writeRefreshState(const std::string &dir, const std::string &entryId, const std::string &json);
// The answer body: {"phase":"idle","results":[]} when nothing was refreshed; a refresh whose GUI is gone reads as failed.
std::string readRefreshState(const std::string &dir, const std::string &entryId);

// The same for a search for a game in a source (U9), file matches-<entryId>.
void writeMatchState(const std::string &dir, const std::string &entryId, const std::string &json);
std::string readMatchState(const std::string &dir, const std::string &entryId);

}  // namespace api
