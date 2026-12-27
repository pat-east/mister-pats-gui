#include "Storage.h"

#include <cstdio>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>

#include "DbImport.h"
#include "db/Backup.h"

namespace storage {
namespace {
int latched = -1;                 // -1: not latched
thread_local int flatOnly = 0;
std::string testDatabase;         // set by tests
}  // namespace

bool switchSet(const std::string &developerModeFile, const std::string &switchFile) {
    return access(developerModeFile.c_str(), F_OK) == 0 && access(switchFile.c_str(), F_OK) == 0;
}

bool migrationPending() {
    if (!switchSet()) return false;
    db::Database *d = db::open(kDatabaseFile);
    if (!d || dbimport::takenOver(*d)) return false;
    return access(MISTER_PAT_ROOT "/gamesdb/catalog.tsv", F_OK) == 0 || access(MISTER_PAT_ROOT "/favorites.txt", F_OK) == 0;
}

bool migrate() {
    db::Database *d = db::open(testDatabase.empty() ? std::string(kDatabaseFile) : testDatabase);
    return d && dbimport::flatFiles(*d);
}

void repairDatabase() {
    constexpr const char *kChecked = "/tmp/mister-pat-database-checked";
    if (!switchSet() || access(kChecked, F_OK) == 0) return;
    db::repair(kDatabaseFile, std::time(nullptr));
    if (FILE *marker = std::fopen(kChecked, "w")) std::fclose(marker);
}

void latch() { latched = switchSet() && !migrationPending() ? 1 : 0; }

bool useSqlite() {
    if (!testDatabase.empty()) return true;
    return latched >= 0 ? latched == 1 : switchSet() && !migrationPending();
}

db::Database *database() {
    db::Database *d = db::open(testDatabase.empty() ? std::string(kDatabaseFile) : testDatabase);
    if (!d) return d;
    dbimport::flatFiles(*d);
    if (testDatabase.empty()) dbimport::restoredLists(*d, MISTER_PAT_ROOT "/db/restored", MISTER_PAT_ROOT);
    return d;
}

std::string backupLists() {
    if (!useSqlite()) return {};
    const std::string directory = "/tmp/mister-pat-backup-lists";
    mkdir(directory.c_str(), 0700);
    db::Database *d = database();
    return d && dbimport::exportLists(*d, directory) ? directory : std::string();
}

bool inDatabase(const std::string &file, const char *deviceFile) { return flatOnly == 0 && file == deviceFile && useSqlite(); }

void useDatabaseForTest(const std::string &databaseFile) { testDatabase = databaseFile; }

FlatFilesOnly::FlatFilesOnly() { ++flatOnly; }
FlatFilesOnly::~FlatFilesOnly() { --flatOnly; }

}  // namespace storage
