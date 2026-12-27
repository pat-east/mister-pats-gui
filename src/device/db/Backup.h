#pragma once

// Copies of the database and the repair of a damaged one (docs/DATABASE.md, section 9). Each call opens its own connection, so a backup
// never holds up the one the program works with. The copies of `<dir>/pats.db` are in `<dir>/backups/`:
//   pats-YYYYMMDD.db      once a day, when something changed
//   pats.pre-<id>.db      before a migration

#include <atomic>
#include <ctime>
#include <string>

namespace db {

enum class Health { Ok, Damaged, Unknown };   // Unknown: it could not be looked at (busy, unreadable, missing): leave it alone
Health check(const std::string &file);

std::string backupDirectory(const std::string &file);

// A compact copy, checked before it gets its name. `stop` may end it early. False leaves no file behind.
bool snapshot(const std::string &file, const std::string &target, const std::atomic<bool> *stop = nullptr);

// Today's copy, unless there is one already, nothing changed since the last one, or the clock is not set. Removes the copies that are
// too old: the last 7 days and the newest of each of the last 4 weeks are kept. True when a copy was made.
bool dailyBackup(const std::string &file, std::time_t now, const std::atomic<bool> *stop = nullptr);
bool preMigrationBackup(const std::string &file, const std::string &migrationId);   // the last 3 are kept

// A damaged file is set aside as pats.corrupt-<time>.db (never deleted) and the newest copy that passes the check takes its place.
enum class Repair { None, Restored, Fresh, Failed };   // Fresh: no usable copy, the file is gone and will be created anew
Repair repair(const std::string &file, std::time_t now);

}  // namespace db
