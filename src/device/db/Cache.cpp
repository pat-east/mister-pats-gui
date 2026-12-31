#include "Cache.h"

#include <cstdlib>
#include <dirent.h>
#include <mutex>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "DebugLog.h"
#include "Paths.h"
#include "sqlite3.h"

namespace db {
namespace cache {
namespace {

constexpr int kLayout = 1;   // another number in the file: it is emptied, nothing is migrated
constexpr int kWaitMs = 30 * 1000;

std::mutex mutex;
const char *const kCardFile = MISTER_PAT_ROOT "/db/cache.db";
const char *const kRamFile = "/tmp/mister-pat-cache.db";
std::string card = kCardFile;   // the copy that outlasts a restart
std::string work = kRamFile;    // the database that is used, in RAM
sqlite3 *handle = nullptr;
ino_t inode = 0;
bool said = false;   // a file that cannot be opened is reported once

// There while the RAM copy holds something the card's does not. A file, so that both processes see it.
std::string changedMark() { return work + ".changed"; }

struct FileLock {
    int fd;
    explicit FileLock(const std::string &file) : fd(::open(file.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644)) { if (fd >= 0) flock(fd, LOCK_EX); }
    ~FileLock() { if (fd >= 0) ::close(fd); }
    FileLock(const FileLock &) = delete;
};

void close() {
    sqlite3_close_v2(handle);   // also when a statement of the failed call still lives
    handle = nullptr;
}

void removeWorkFiles() {
    for (const char *suffix : {"", "-wal", "-shm", "-journal"}) ::unlink((work + suffix).c_str());
    ::unlink(changedMark().c_str());
}

// In large pieces (few writes to a card that waits for each), under another name until it is complete.
bool copyFile(const std::string &from, const std::string &to) {
    const int in = ::open(from.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    const std::string part = to + ".part";
    const int out = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = out >= 0;
    std::vector<char> buffer(1024 * 1024);
    while (ok) {
        const ssize_t got = ::read(in, buffer.data(), buffer.size());
        if (got <= 0) { ok = got == 0; break; }
        ssize_t done = 0;
        while (ok && done < got) {
            const ssize_t put = ::write(out, buffer.data() + done, size_t(got - done));
            ok = put > 0;
            done += ok ? put : 0;
        }
    }
    ::close(in);
    if (out >= 0 && ::close(out) != 0) ok = false;
    if (ok) ok = ::rename(part.c_str(), to.c_str()) == 0;
    if (!ok) ::unlink(part.c_str());
    return ok;
}

void markChanged() {
    const int fd = ::open(changedMark().c_str(), O_CREAT | O_WRONLY | O_CLOEXEC, 0644);
    if (fd >= 0) ::close(fd);
}

// The text files the caches were kept in until 0.10.19: nobody reads them any more.
void removeOldFiles() {
    for (const char *name : {"/romids.tsv", "/boxart-index.tsv", "/boxart-misses.tsv", "/scrape-misses.txt", "/arcade-check.tsv", "/cache/core-check.tsv"})
        ::unlink((std::string(MISTER_PAT_ROOT) + name).c_str());
    for (const char *name : {"/version-groups", "/scrape-index", "/disc-cache/index"}) {
        const std::string directory = std::string(MISTER_PAT_ROOT) + name;
        if (DIR *dir = opendir(directory.c_str())) {
            while (const dirent *entry = readdir(dir)) ::unlink((directory + "/" + entry->d_name).c_str());
            closedir(dir);
            ::rmdir(directory.c_str());
        }
    }
}

bool damaged() {
    const int code = handle ? sqlite3_errcode(handle) : SQLITE_OK;
    return code == SQLITE_CORRUPT || code == SQLITE_NOTADB;
}

bool exec(const char *sql) { return sqlite3_exec(handle, sql, nullptr, nullptr, nullptr) == SQLITE_OK; }

class Statement {
public:
    explicit Statement(const char *sql) { sqlite3_prepare_v2(handle, sql, -1, &statement_, nullptr); }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement(const Statement &) = delete;
    Statement &text(const std::string &value) { sqlite3_bind_text(statement_, ++bound_, value.data(), int(value.size()), SQLITE_TRANSIENT); return *this; }
    bool row() { return statement_ && sqlite3_step(statement_) == SQLITE_ROW; }
    // Runs a statement that returns nothing and makes it ready for the next values.
    bool run() {
        if (!statement_) return false;
        const bool ok = sqlite3_step(statement_) == SQLITE_DONE;
        sqlite3_reset(statement_);
        sqlite3_clear_bindings(statement_);
        bound_ = 0;
        return ok;
    }
    std::string at(int column) const {
        const unsigned char *value = sqlite3_column_text(statement_, column);
        return value ? std::string(reinterpret_cast<const char *>(value), size_t(sqlite3_column_bytes(statement_, column))) : std::string();
    }

private:
    sqlite3_stmt *statement_ = nullptr;
    int bound_ = 0;
};

// Brings an opened file to this layout.
bool prepare() {
    if (!exec("PRAGMA journal_mode=WAL") || !exec("PRAGMA synchronous=OFF")) return false;   // RAM: there is no card to wait for
    int layout = 0;
    {
        Statement s("PRAGMA user_version");
        if (!s.row()) return false;
        layout = std::atoi(s.at(0).c_str());
    }
    if (layout == kLayout) return true;
    // Looked at again under the write lock: the other process may be doing the same.
    if (!exec("BEGIN IMMEDIATE")) return false;
    {
        Statement s("PRAGMA user_version");
        layout = s.row() ? std::atoi(s.at(0).c_str()) : 0;
    }
    if (layout != kLayout) {
        if (!exec("DROP TABLE IF EXISTS tbl_cache") ||
            !exec("CREATE TABLE tbl_cache (cch_name TEXT, cch_key TEXT, cch_stamp TEXT, cch_value TEXT, PRIMARY KEY (cch_name, cch_key)) WITHOUT ROWID") ||
            !exec(("PRAGMA user_version = " + std::to_string(kLayout)).c_str())) {
            exec("ROLLBACK");
            return false;
        }
    }
    return exec("COMMIT");
}

bool connect() {
    struct stat st;
    if (handle && stat(work.c_str(), &st) == 0 && st.st_ino == inode) return true;
    close();   // not open yet, or another file is under the name now
    const size_t slash = card.find_last_of('/');
    const std::string folder = slash == std::string::npos ? std::string(".") : card.substr(0, slash);
    mkdir(folder.c_str(), 0755);
    if (stat(folder.c_str(), &st) != 0) return false;   // no card folder, no cache
    for (int attempt = 0; attempt < 2; ++attempt) {
        {
            // The first use after a start of the machine takes the card's copy into RAM.
            const FileLock lock(work + ".lock");
            if (access(work.c_str(), F_OK) != 0) {
                if (access(card.c_str(), F_OK) == 0) copyFile(card, work);
                else if (card == kCardFile) removeOldFiles();
            }
        }
        if (sqlite3_open(work.c_str(), &handle) == SQLITE_OK) {
            sqlite3_busy_timeout(handle, kWaitMs);
            if (prepare() && stat(work.c_str(), &st) == 0) {
                inode = st.st_ino;
                said = false;
                return true;
            }
        }
        const bool broken = damaged();
        close();
        if (!broken) break;
        DebugLog::warn("cache database: damaged, made anew");
        removeWorkFiles();
        ::unlink(card.c_str());
    }
    if (!said) DebugLog::warn("cache database: cannot open " + work);
    said = true;
    return false;
}

// Called after a statement failed: a damaged file is dropped, the next call makes a new one.
bool failed() {
    const bool broken = damaged();
    if (handle) DebugLog::warn(std::string("cache database: ") + sqlite3_errmsg(handle));
    if (handle && !sqlite3_get_autocommit(handle)) exec("ROLLBACK");
    if (broken) {
        close();
        removeWorkFiles();
        ::unlink(card.c_str());
    }
    return false;
}

bool write(const std::string &name, const std::vector<Item> &items, bool onlyThese) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connect()) return false;
    const int before = sqlite3_total_changes(handle);
    if (!exec("BEGIN IMMEDIATE")) return failed();
    if (onlyThese) {
        std::set<std::string> keep;
        for (const Item &item : items) keep.insert(item.key);
        std::vector<std::string> gone;
        {
            Statement s("SELECT cch_key FROM tbl_cache WHERE cch_name = ?");
            s.text(name);
            while (s.row())
                if (!keep.count(s.at(0))) gone.push_back(s.at(0));
        }
        Statement s("DELETE FROM tbl_cache WHERE cch_name = ? AND cch_key = ?");
        for (const std::string &key : gone)
            if (!s.text(name).text(key).run()) return failed();
    }
    {
        // An entry that is the same already is not written again.
        Statement s("INSERT INTO tbl_cache (cch_name, cch_key, cch_stamp, cch_value) VALUES (?, ?, ?, ?) "
                    "ON CONFLICT (cch_name, cch_key) DO UPDATE SET cch_stamp = excluded.cch_stamp, cch_value = excluded.cch_value "
                    "WHERE cch_stamp IS NOT excluded.cch_stamp OR cch_value IS NOT excluded.cch_value");
        for (const Item &item : items)
            if (!s.text(name).text(item.key).text(item.stamp).text(item.value).run()) return failed();
    }
    if (!exec("COMMIT")) return failed();
    if (sqlite3_total_changes(handle) != before) markChanged();
    return true;
}

}  // namespace

void setFile(const std::string &path) {
    std::lock_guard<std::mutex> lock(mutex);
    close();
    card = path.empty() ? std::string(kCardFile) : path;
    work = path.empty() ? std::string(kRamFile) : path + ".ram";
    said = false;
}

bool get(const std::string &name, const std::string &key, Item &out) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connect()) return false;
    Statement s("SELECT cch_stamp, cch_value FROM tbl_cache WHERE cch_name = ? AND cch_key = ?");
    if (!s.text(name).text(key).row()) {
        if (damaged()) failed();
        return false;
    }
    out = {key, s.at(0), s.at(1)};
    return true;
}

std::vector<Item> all(const std::string &name) {
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<Item> out;
    if (!connect()) return out;
    {
        Statement s("SELECT cch_key, cch_stamp, cch_value FROM tbl_cache WHERE cch_name = ? ORDER BY cch_key");
        s.text(name);
        while (s.row()) out.push_back({s.at(0), s.at(1), s.at(2)});
    }
    if (damaged()) {
        failed();
        out.clear();
    }
    return out;
}

bool put(const std::string &name, const Item &item) { return write(name, {item}, false); }

bool putAll(const std::string &name, const std::vector<Item> &items) { return items.empty() || write(name, items, false); }

bool replace(const std::string &name, const std::vector<Item> &items) { return write(name, items, true); }

bool clear(const std::string &name) { return write(name, {}, true); }

bool clearAll() {
    std::lock_guard<std::mutex> lock(mutex);
    if (!connect()) return false;
    // The RAM copy is emptied in place rather than deleted: the other process may have it open, and deleting a database under an open
    // connection can damage the one made in its place.
    if (!exec("DELETE FROM tbl_cache")) {
        const bool broken = damaged();
        failed();
        return broken && connect();
    }
    exec("VACUUM");
    const FileLock guard(work + ".lock");
    ::unlink(changedMark().c_str());
    return ::unlink(card.c_str()) == 0 || errno == ENOENT;
}

bool persist() {
    std::lock_guard<std::mutex> lock(mutex);
    if (access(changedMark().c_str(), F_OK) != 0) return true;
    if (!connect()) return false;
    const FileLock guard(work + ".lock");
    // Taken off first: what changes while the copy is made marks it again.
    ::unlink(changedMark().c_str());
    const std::string snapshot = work + ".snapshot";
    ::unlink(snapshot.c_str());
    bool ok = false;
    {
        Statement s("VACUUM INTO ?");   // one consistent, compact file, also while the other process writes
        ok = s.text(snapshot).run();
    }
    ok = ok && copyFile(snapshot, card);
    struct stat st;
    if (ok && stat(card.c_str(), &st) == 0) DebugLog::info("cache database: written to the card, " + std::to_string(st.st_size / 1024) + " KB");
    ::unlink(snapshot.c_str());
    if (!ok) {
        DebugLog::warn("cache database: could not be written to the card");
        markChanged();
    }
    return ok;
}

}  // namespace cache
}  // namespace db
