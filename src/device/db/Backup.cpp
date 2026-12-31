#include "Backup.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include "DebugLog.h"
#include "sqlite3.h"

namespace db {
namespace {

// The MiSTer has no battery: before the network sets the clock a date means nothing, and a copy named by it would be rotated wrongly.
constexpr std::time_t kClockSet = 1767225600;   // 2026-01-01
constexpr size_t kDays = 7, kWeeks = 4, kPreMigration = 3;

struct Connection {
    sqlite3 *handle = nullptr;
    int code;
    explicit Connection(const std::string &file) {
        code = sqlite3_open_v2(file.c_str(), &handle, SQLITE_OPEN_READWRITE, nullptr);
        if (code == SQLITE_OK) sqlite3_busy_timeout(handle, 5000);
    }
    ~Connection() { sqlite3_close(handle); }
};

bool damage(int code) { return (code & 0xff) == SQLITE_CORRUPT || (code & 0xff) == SQLITE_NOTADB; }

Health verdict(const std::string &file, const char *pragma) {
    Connection c(file);
    if (c.code != SQLITE_OK) return damage(c.code) ? Health::Damaged : Health::Unknown;
    sqlite3_stmt *s = nullptr;
    int code = sqlite3_prepare_v2(c.handle, pragma, -1, &s, nullptr);
    Health health = Health::Unknown;
    if (code == SQLITE_OK) {
        code = sqlite3_step(s);
        if (code == SQLITE_ROW) {
            const char *text = reinterpret_cast<const char *>(sqlite3_column_text(s, 0));
            health = text && std::strcmp(text, "ok") == 0 ? Health::Ok : Health::Damaged;
        }
    }
    if (health == Health::Unknown && damage(code)) health = Health::Damaged;
    sqlite3_finalize(s);
    return health;
}

// The count of changes kept in the file (Database.cpp). Empty when it cannot be read.
std::string changeCount(const std::string &file) {
    Connection c(file);
    std::string out;
    sqlite3_stmt *s = nullptr;
    if (c.code == SQLITE_OK && sqlite3_prepare_v2(c.handle, "SELECT met_value FROM tbl_meta WHERE met_name = 'change.seq'", -1, &s, nullptr) == SQLITE_OK &&
        sqlite3_step(s) == SQLITE_ROW) {
        const unsigned char *value = sqlite3_column_text(s, 0);
        if (value) out = reinterpret_cast<const char *>(value);
    }
    sqlite3_finalize(s);
    return out;
}

std::string directoryOf(const std::string &file) {
    const size_t slash = file.find_last_of('/');
    return slash == std::string::npos ? std::string(".") : file.substr(0, slash);
}
std::string stemOf(const std::string &file) {
    const std::string name = file.substr(file.find_last_of('/') + 1);   // npos + 1 is 0
    return name.substr(0, name.rfind('.'));
}

std::vector<std::string> namesIn(const std::string &directory) {
    std::vector<std::string> names;
    if (DIR *d = opendir(directory.c_str())) {
        while (dirent *entry = readdir(d)) names.push_back(entry->d_name);
        closedir(d);
    }
    return names;
}
bool startsWith(const std::string &s, const std::string &with) { return s.compare(0, with.size(), with) == 0; }
bool endsWith(const std::string &s, const std::string &with) { return s.size() >= with.size() && s.compare(s.size() - with.size(), with.size(), with) == 0; }

// Newest first: the dates and the migration numbers in the names sort as text.
std::vector<std::string> copies(const std::string &directory, const std::string &prefix) {
    std::vector<std::string> out;
    for (const std::string &name : namesIn(directory))
        if (startsWith(name, prefix) && endsWith(name, ".db")) out.push_back(name);
    std::sort(out.rbegin(), out.rend());
    return out;
}

std::string stamp(std::time_t when, const char *format) {
    char text[32] = {0};
    std::tm parts;
    localtime_r(&when, &parts);
    std::strftime(text, sizeof(text), format, &parts);
    return text;
}

std::string weekOf(const std::string &yyyymmdd) {
    std::tm parts = {};
    if (std::sscanf(yyyymmdd.c_str(), "%4d%2d%2d", &parts.tm_year, &parts.tm_mon, &parts.tm_mday) != 3) return yyyymmdd;
    parts.tm_year -= 1900;
    parts.tm_mon -= 1;
    parts.tm_hour = 12;
    const std::time_t when = std::mktime(&parts);
    return stamp(when, "%G-%V");
}

void rotate(const std::string &directory, const std::string &stem) {
    const std::string prefix = stem + "-";
    std::set<std::string> weeks;
    size_t days = 0;
    for (const std::string &name : copies(directory, prefix)) {
        const bool recent = days++ < kDays;
        const std::string week = weekOf(name.substr(prefix.size(), 8));
        const bool newestOfWeek = !weeks.count(week) && weeks.size() < kWeeks;
        if (newestOfWeek) weeks.insert(week);
        if (!recent && !newestOfWeek) ::unlink((directory + "/" + name).c_str());
    }
}

// In large pieces: the card is mounted to wait for every write, so a copy in small ones takes many times as long.
bool copyFile(const std::string &from, const std::string &to) {
    const int in = ::open(from.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    const int out = ::open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = out >= 0;
    std::vector<char> buffer(1024 * 1024);
    while (ok) {
        const ssize_t got = ::read(in, buffer.data(), buffer.size());
        if (got <= 0) { ok = got == 0; break; }
        for (ssize_t done = 0, put = 0; ok && done < got; done += put) {
            put = ::write(out, buffer.data() + done, size_t(got - done));
            ok = put > 0;
        }
    }
    if (ok) ok = ::fsync(out) == 0;
    ::close(in);
    if (out >= 0 && ::close(out) != 0) ok = false;
    return ok;
}

int stopRequested(void *stop) { return static_cast<const std::atomic<bool> *>(stop)->load() ? 1 : 0; }

}  // namespace

Health check(const std::string &file) { return verdict(file, "PRAGMA quick_check(1)"); }

std::string backupDirectory(const std::string &file) { return directoryOf(file) + "/backups"; }

// The copy is built and checked in RAM and then put on the card in one piece: SQLite writing it there page by page took ten
// seconds and 6500 writes for 9 MB.
bool snapshot(const std::string &file, const std::string &target, const std::atomic<bool> *stop) {
    mkdir(directoryOf(target).c_str(), 0755);
    const std::string temporary = target + ".tmp";
    const std::string work = "/tmp/mister-pat-backup-" + std::to_string(::getpid()) + "-" + target.substr(target.find_last_of('/') + 1);
    ::unlink(temporary.c_str());
    ::unlink(work.c_str());
    bool ok = false;
    {
        Connection c(file);
        if (c.code == SQLITE_OK) {
            if (stop) sqlite3_progress_handler(c.handle, 1000, stopRequested, const_cast<std::atomic<bool> *>(stop));
            sqlite3_stmt *s = nullptr;
            if (sqlite3_prepare_v2(c.handle, "VACUUM INTO ?", -1, &s, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(s, 1, work.c_str(), -1, SQLITE_TRANSIENT);
                ok = sqlite3_step(s) == SQLITE_DONE;
            }
            if (!ok && !(stop && stop->load())) DebugLog::error(std::string("database: backup failed: ") + sqlite3_errmsg(c.handle));
            sqlite3_finalize(s);
        }
    }
    ok = ok && verdict(work, "PRAGMA integrity_check(1)") == Health::Ok && copyFile(work, temporary) &&
         ::rename(temporary.c_str(), target.c_str()) == 0;
    ::unlink(work.c_str());
    if (!ok) ::unlink(temporary.c_str());
    return ok;
}

bool dailyBackup(const std::string &file, std::time_t now, const std::atomic<bool> *stop) {
    if (now < kClockSet || access(file.c_str(), F_OK) != 0) return false;
    const std::string directory = backupDirectory(file), stem = stemOf(file);
    const std::string target = directory + "/" + stem + "-" + stamp(now, "%Y%m%d") + ".db";
    if (access(target.c_str(), F_OK) == 0) return false;
    const std::vector<std::string> made = copies(directory, stem + "-");
    if (!made.empty()) {
        const std::string last = changeCount(directory + "/" + made.front());
        if (!last.empty() && last == changeCount(file)) return false;
    }
    // Left behind when the GUI ended during a copy.
    for (const std::string &name : namesIn(directory))
        if (endsWith(name, ".tmp")) ::unlink((directory + "/" + name).c_str());
    if (!snapshot(file, target, stop)) return false;
    rotate(directory, stem);
    DebugLog::info("database: backup " + target);
    return true;
}

bool preMigrationBackup(const std::string &file, const std::string &migrationId) {
    const std::string directory = backupDirectory(file), prefix = stemOf(file) + ".pre-";
    if (!snapshot(file, directory + "/" + prefix + migrationId + ".db")) return false;
    const std::vector<std::string> made = copies(directory, prefix);
    for (size_t i = kPreMigration; i < made.size(); ++i) ::unlink((directory + "/" + made[i]).c_str());
    return true;
}

bool mirrorBackups(const std::string &file, const std::vector<std::string> &folders, const std::atomic<bool> *stop) {
    const std::string directory = backupDirectory(file), stem = stemOf(file);
    bool all = true;
    for (const std::string &folder : folders) {
        bool made = false;
        for (const std::string &prefix : {stem + "-", stem + ".pre-"}) {
            const std::vector<std::string> own = copies(directory, prefix);
            if (own.empty() || (stop && stop->load())) continue;
            const std::string target = folder + "/" + own.front();
            if (access(target.c_str(), F_OK) == 0) continue;
            for (size_t slash = folder.find('/', 1); slash != std::string::npos; slash = folder.find('/', slash + 1))
                mkdir(folder.substr(0, slash).c_str(), 0755);
            mkdir(folder.c_str(), 0755);
            const std::string temporary = target + ".tmp";
            if (!copyFile(directory + "/" + own.front(), temporary) || ::rename(temporary.c_str(), target.c_str()) != 0) {
                ::unlink(temporary.c_str());
                all = false;
                continue;
            }
            made = true;
            DebugLog::info("database: backup copied to " + target);
        }
        if (!made) continue;
        rotate(folder, stem);
        const std::vector<std::string> before = copies(folder, stem + ".pre-");
        for (size_t i = kPreMigration; i < before.size(); ++i) ::unlink((folder + "/" + before[i]).c_str());
    }
    return all;
}

Repair repair(const std::string &file, std::time_t now) {
    if (access(file.c_str(), F_OK) != 0 || check(file) != Health::Damaged) return Repair::None;
    DebugLog::error("database: damaged: " + file);

    const std::string directory = backupDirectory(file), stem = stemOf(file);
    std::vector<std::pair<std::time_t, std::string>> candidates;   // by the time they were written
    std::vector<std::string> names = copies(directory, stem + "-");
    for (const std::string &name : copies(directory, stem + ".pre-")) names.push_back(name);
    for (const std::string &name : names) {
        struct stat st;
        if (stat((directory + "/" + name).c_str(), &st) == 0) candidates.push_back({st.st_mtime, directory + "/" + name});
    }
    std::sort(candidates.rbegin(), candidates.rend());

    // The copy is put ready first: a power cut never leaves neither the old file nor the restored one.
    const std::string ready = file + ".restore";
    std::string from;
    std::time_t made = 0;
    for (const auto &candidate : candidates)
        if (check(candidate.second) == Health::Ok && copyFile(candidate.second, ready)) {
            made = candidate.first;
            from = candidate.second;
            break;
        }

    const std::string aside = directoryOf(file) + "/" + stem + ".corrupt-" + stamp(now, "%Y%m%d-%H%M%S") + ".db";
    if (::rename(file.c_str(), aside.c_str()) != 0) {
        ::unlink(ready.c_str());
        return Repair::Failed;
    }
    ::rename((file + "-wal").c_str(), (aside + "-wal").c_str());
    ::unlink((file + "-shm").c_str());
    if (from.empty()) {
        DebugLog::error("database: no usable backup, starting a new file; the damaged one is " + aside);
        return Repair::Fresh;
    }
    if (::rename(ready.c_str(), file.c_str()) != 0) return Repair::Failed;
    DebugLog::warn("database: restored " + from + " (" + std::to_string(std::max<long long>(0, (long long)(now - made) / 3600)) +
                   " hours old); the damaged file is " + aside);
    return Repair::Restored;
}

}  // namespace db
