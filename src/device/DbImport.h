#pragma once

// Taking the flat files over into the database (the migration step for existing users), and the game list in its file form. The flat files are
// only read, never changed or removed.

#include <string>

#include "db/Database.h"

namespace dbimport {

// Once per database: the game list, favorites, recently played, playlists and version choices. Nothing to take over is fine (a new user).
// False when something could not be written; it is tried again at the next start.
bool flatFiles(db::Database &database);

bool takenOver(db::Database &database);

// The game list between the database and a directory in the form GameDatabase reads and writes.
bool importGameList(db::Database &database, const std::string &directory);
bool exportGameList(db::Database &database, const std::string &directory);

// The settings backup holds favorites.txt and history.txt. On the database side they are written from the database for the archive, and
// after a restore (tools/restore-mister-pat.sh leaves `marker`) the restored files are taken over again.
bool exportLists(db::Database &database, const std::string &directory);
bool restoredLists(db::Database &database, const std::string &marker, const std::string &directory);

}  // namespace dbimport
