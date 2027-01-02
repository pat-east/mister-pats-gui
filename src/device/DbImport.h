#pragma once

// Taking the flat files over into the database (the migration step for existing users), and the game list in its file form. The flat files are
// only read, never changed or removed.

#include <map>
#include <string>

#include "Paths.h"
#include "db/Database.h"

namespace dbimport {

// Once per database: the game list, favorites, recently played, playlists and version choices. Nothing to take over is fine (a new user).
// False when something could not be written; it is tried again at the next start.
bool flatFiles(db::Database &database, const db::Progress &progress = db::Progress());

bool takenOver(db::Database &database);

// The settings files (preferences, hidden systems, core choices), once per database. Separate from flatFiles(), so a database that already
// holds the lists takes them over as well. The keys and accounts are taken over by their own stores (storage::changedByHand).
bool settings(db::Database &database, const std::string &directory = MISTER_PAT_ROOT);
bool settingsTakenOver(db::Database &database);
// The settings files as the database has them, for the backup archive.
bool exportSettings(db::Database &database, const std::string &directory);

// The game list between the database and a directory in the form GameDatabase reads and writes.
// `known`: ROM ids by full path that are known already; only the other files are read (on a network share, asking for every file takes minutes).
bool importGameList(db::Database &database, const std::string &directory, const db::Progress &progress = db::Progress(),
                    const std::map<std::string, std::string> *known = nullptr);
bool exportGameList(db::Database &database, const std::string &directory);

// The settings backup holds the lists and the settings files. On the database side they are written from the database for the archive, and
// after a restore (tools/restore-mister-pat.sh leaves `marker`) the restored files are taken over again.
bool exportLists(db::Database &database, const std::string &directory);
bool restored(db::Database &database, const std::string &marker, const std::string &directory);

}  // namespace dbimport
