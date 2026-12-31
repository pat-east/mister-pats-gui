#pragma once

// Which side the stores use, and the database they share (docs/MILESTONES.md, "Two ways behind one interface"). The database is the side
// in use; the flat files are read once, to take them over, and count only until then or when the database cannot be opened. Either-or.

#include <functional>
#include <string>

#include "Paths.h"
#include "db/Database.h"

namespace storage {

constexpr const char *kDeveloperModeFile = MISTER_PAT_ROOT "/developer-mode";
constexpr const char *kDatabaseFile = MISTER_PAT_ROOT "/db/pats.db";

// Existing users: there are flat files and the database has not taken them over yet. Until migrate() has run (the GUI's
// library update), everything stays on the flat-file side.
bool migrationPending();
bool migrate(const std::function<void(float)> &progress = std::function<void(float)>());   // progress: 0..1, on the calling thread

// The GUI calls latch() at its start: the side is then the same for the whole run. A process that does not (the API service) follows
// what the files say at the moment.
void latch();
bool useSqlite();
// The database cannot be opened: everything stays with the flat files, and the GUI says so.
bool databaseUnavailable();

// Looks at the database and restores it from a backup when it is damaged (db/Backup.h). Once per boot, before the GUI opens it: the
// file is read whole, and damage comes with a power cut, which is followed by a boot.
void repairDatabase();

// The database, with the flat files taken over into it the first time. Null when it cannot be opened.
db::Database *database();
// Whether a store holding `file` keeps it in the database: only the device's own file, and not while the flat files are being taken over.
bool inDatabase(const std::string &file, const char *deviceFile);

// The database for the settings in `file` (the device's own `deviceFile`), or null: then the flat file is used. That is the case on the
// flat-file side, and as the safety net when the database cannot be opened or has not taken the settings over.
db::Database *settings(const std::string &file, const char *deviceFile);
// Keys that are also files a user edits by hand (TheGamesDB, ScreenScraper.fr, RetroAchievements): true when the file says something else
// than it did when last looked at, which is then remembered. The file then wins over the database.
bool changedByHand(db::Database &database, const std::string &name, const std::string &fileValue);

// For the settings backup: a folder with the lists and settings files as the database has them, to be archived instead of the flat files.
// Empty on the flat-file side, or when it cannot be written.
std::string backupLists();

// Tests: the database side over a scratch file.
// `directory`: where the hand-editable files (KeptFile.h) are looked for instead of the device's folder.
void useDatabaseForTest(const std::string &databaseFile, const std::string &directory = std::string());

// While one lives (on this thread), every store reads and writes its flat file.
class FlatFilesOnly {
public:
    FlatFilesOnly();
    ~FlatFilesOnly();
};

}  // namespace storage
