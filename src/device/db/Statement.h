#pragma once

// What the files of this folder share to reach SQLite (docs/DATABASE.md, rules 11 and 12): the open connection and the statement.
// Nothing outside src/device/db/ includes this.

#include <mutex>
#include <string>
#include <sys/types.h>
#include <utility>
#include <vector>

#include "Database.h"
#include "DebugLog.h"
#include "sqlite3.h"

namespace db {

class Database {
public:
    sqlite3 *handle = nullptr;
    std::recursive_mutex mutex;   // one connection per process, shared by its threads
    int depth = 0;                // open Transaction scopes
    int changesBefore = 0;        // sqlite3_total_changes when the outer scope began
    long durable = 0;             // durable commits
    std::string file;
    ino_t inode = 0;              // another file under the same name (restored from a backup) is opened anew
    ~Database() { if (handle) sqlite3_close(handle); }
};

using Lock = std::lock_guard<std::recursive_mutex>;

inline bool exec(Database &d, const char *sql) {
    Lock lock(d.mutex);
    char *error = nullptr;
    if (sqlite3_exec(d.handle, sql, nullptr, nullptr, &error) == SQLITE_OK) return true;
    DebugLog::error(std::string("database: ") + (error ? error : "failed"));
    sqlite3_free(error);
    return false;
}

// A prepared statement; values are always bound, never put into the text.
class Statement {
public:
    Statement(Database &d, const char *sql) : lock_(d.mutex), database_(d) {
        if (sqlite3_prepare_v2(d.handle, sql, -1, &statement_, nullptr) != SQLITE_OK) DebugLog::error(std::string("database: ") + sqlite3_errmsg(d.handle));
    }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement &text(const std::string &value) { sqlite3_bind_text(statement_, ++bound_, value.data(), int(value.size()), SQLITE_TRANSIENT); return *this; }
    Statement &number(long long value) { sqlite3_bind_int64(statement_, ++bound_, value); return *this; }
    bool row() { return statement_ && sqlite3_step(statement_) == SQLITE_ROW; }
    // Runs a statement that returns nothing and makes it ready for the next values.
    bool run() {
        if (!statement_) return false;
        const bool ok = sqlite3_step(statement_) == SQLITE_DONE;
        if (!ok) DebugLog::error(std::string("database: ") + sqlite3_errmsg(database_.handle));
        sqlite3_reset(statement_);
        sqlite3_clear_bindings(statement_);
        bound_ = 0;
        return ok;
    }
    std::string textAt(int column) const {
        const unsigned char *value = sqlite3_column_text(statement_, column);
        return value ? std::string(reinterpret_cast<const char *>(value), size_t(sqlite3_column_bytes(statement_, column))) : std::string();
    }
    long long numberAt(int column) const { return sqlite3_column_int64(statement_, column); }

private:
    Lock lock_;
    Database &database_;
    sqlite3_stmt *statement_ = nullptr;
    int bound_ = 0;
};

// Defined in Database.cpp.
std::string gameIdFor(Database &database, const std::string &system, const std::string &of);   // the id of a new game
std::string join(const std::vector<Root> &roots, const std::string &rootId, const std::string &path);   // the full path
std::pair<std::string, std::string> split(const std::vector<Root> &roots, const std::string &path);    // (root id, path below it)

}  // namespace db
