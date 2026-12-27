// The database's backups and repair (docs/DATABASE.md, section 9), over scratch files.  make -C tests

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "DatabaseBackupJob.h"
#include "db/Backup.h"
#include "db/Database.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-92s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
bool exists(const std::string &path) { struct stat st; return ::stat(path.c_str(), &st) == 0; }
std::vector<std::string> names(const std::string &directory, const std::string &containing) {
    std::vector<std::string> out;
    if (DIR *d = opendir(directory.c_str())) {
        while (dirent *entry = readdir(d))
            if (std::string(entry->d_name).find(containing) != std::string::npos) out.push_back(entry->d_name);
        closedir(d);
    }
    return out;
}
void damage(const std::string &file) {
    ::unlink((file + "-wal").c_str());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << std::string(8192, 'x');
}
bool favorite(const std::string &file, const std::string &name) {
    db::Database *d = db::open(file);
    return d && db::writeList(*d, {"favorites", "favorites", "", "", {{"SNES", "/games/SNES/a.sfc", name}}});
}
std::string favoriteName(const std::string &file) {
    db::Database *d = db::open(file);
    if (!d) return "?";
    const std::vector<db::Entry> entries = db::entries(*d, "favorites");
    return entries.empty() ? "" : entries[0].name;
}

const std::time_t kDay = 86400;
const std::time_t kStart = 1798372800;   // 2026-12-27 12:00 UTC

}  // namespace

int main() {
    char pattern[] = "/tmp/mister-database-XXXXXX";
    const std::string dir = mkdtemp(pattern);
    const std::string file = dir + "/pats.db", backups = db::backupDirectory(file);

    check(favorite(file, "one"), "a new database takes a favorite");
    check(db::check(file) == db::Health::Ok, "it passes the check");
    check(db::repair(file, kStart) == db::Repair::None, "a sound file is left alone");
    check(!db::dailyBackup(file, 1000, nullptr) && !exists(backups), "no backup while the clock is not set");
    check(db::dailyBackup(file, kStart), "the first backup is made");
    check(!db::dailyBackup(file, kStart + 3600), "one a day");
    check(!db::dailyBackup(file, kStart + kDay), "nothing changed: no new one");
    check(favorite(file, "two") && db::dailyBackup(file, kStart + kDay), "a change: the next day makes one");

    for (int day = 2; day < 60; ++day) {
        favorite(file, "day " + std::to_string(day));
        db::dailyBackup(file, kStart + day * kDay);
    }
    const size_t kept = names(backups, "pats-").size();
    check(kept >= 9 && kept <= 11, "the last 7 days and 4 weeks are kept");
    check(names(backups, ".tmp").empty(), "no temporary files");

    damage(file);
    check(db::check(file) == db::Health::Damaged, "damage is noticed");
    check(db::repair(file, kStart + 60 * kDay) == db::Repair::Restored, "the newest backup takes its place");
    check(names(dir, "pats.corrupt-").size() == 1, "the damaged file is kept");
    check(favoriteName(file) == "day 59", "with what the backup held, through a connection opened anew");

    for (const std::string &name : names(backups, "pats-")) damage(backups + "/" + name);
    damage(file);
    check(db::repair(file, kStart + 61 * kDay) == db::Repair::Fresh && !exists(file), "no usable backup: a new file");
    check(favoriteName(file).empty(), "which opens empty");

    const std::string other = dir + "/job.db";
    favorite(other, "job");
    {
        DatabaseBackupJob job;
        job.start(other);
        job.wait();
    }
    check(names(backups, "job-").size() == (std::time(nullptr) >= 1767225600 ? 1u : 0u), "the job makes today's backup");

    check(db::preMigrationBackup(other, "0001_a") && db::preMigrationBackup(other, "0002_b") && db::preMigrationBackup(other, "0003_c") &&
              db::preMigrationBackup(other, "0004_d"),
          "copies before migrations are made");
    check(names(backups, "job.pre-").size() == 3 && !exists(backups + "/job.pre-0001_a.db"), "the last three are kept");

    std::system(("rm -rf '" + dir + "'").c_str());
    std::printf("\n%s\n", failures ? "database: FAILED" : "database: all passed");
    return failures ? 1 : 0;
}
