#pragma once

// Which side the stores use, and the database they share when it is SQLite (docs/MILESTONES.md, "Two ways behind one switch"). Either-or:
// with the switch off the database is never opened; with it on the flat files are only read once, to take them over.

#include <string>

#include "Paths.h"
#include "db/Database.h"

namespace storage {

// The switch is a file, not an entry in the database (it has to be read when there is none). It counts only in developer mode.
constexpr const char *kDeveloperModeFile = MISTER_PAT_ROOT "/developer-mode";
constexpr const char *kSqliteSwitchFile = MISTER_PAT_ROOT "/use-sqlite";
constexpr const char *kDatabaseFile = MISTER_PAT_ROOT "/db/pats.db";

bool switchSet(const std::string &developerModeFile = kDeveloperModeFile, const std::string &switchFile = kSqliteSwitchFile);
// Existing users: the switch is on, there are flat files and the database has not taken them over yet. Until migrate() has run (the GUI's
// library update), everything stays on the flat-file side.
bool migrationPending();
bool migrate();

// The GUI calls latch() at its start, so that a change of the switch takes effect at its next start. A process that does not (the API service)
// follows the switch as it is.
void latch();
bool useSqlite();

// Looks at the database and restores it from a backup when it is damaged (db/Backup.h). Once per boot, before the GUI opens it: the
// file is read whole, and damage comes with a power cut, which is followed by a boot.
void repairDatabase();

// The database, with the flat files taken over into it the first time. Null when it cannot be opened.
db::Database *database();
// Whether a store holding `file` keeps it in the database: only the device's own file, and not while the flat files are being taken over.
bool inDatabase(const std::string &file, const char *deviceFile);

// For the settings backup: a folder with favorites.txt and history.txt as the database has them, to be archived instead of the flat files.
// Empty on the flat-file side, or when it cannot be written.
std::string backupLists();

// Tests: the database side over a scratch file, whatever the switch on a device says.
void useDatabaseForTest(const std::string &databaseFile);

// While one lives (on this thread), every store reads and writes its flat file.
class FlatFilesOnly {
public:
    FlatFilesOnly();
    ~FlatFilesOnly();
};

}  // namespace storage
