#include "Database.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Backup.h"
#include "DebugLog.h"
#include "Migrations.h"
#include "sqlite3.h"

namespace db {

class Database {
public:
    sqlite3 *handle = nullptr;
    std::recursive_mutex mutex;   // one connection per process, shared by its threads
    int depth = 0;                // open Transaction scopes
    int changesBefore = 0;        // sqlite3_total_changes when the outer scope began
    std::string file;
    ino_t inode = 0;              // another file under the same name (restored from a backup) is opened anew
    ~Database() { if (handle) sqlite3_close(handle); }
};

namespace {

using Lock = std::lock_guard<std::recursive_mutex>;

bool exec(Database &d, const char *sql) {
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

bool migrate(Database &d) {
    const int from = schemaVersion(d);
    if (from > supportedSchemaVersion()) DebugLog::warn("database: written by a newer release (schema " + std::to_string(from) + ")");
    // A copy of a file that holds data, before the first pending step. The steps only add, so a failed copy does not hold them back.
    for (int i = 0; from > 0 && i < kMigrationCount; ++i) {
        if (kMigrations[i].version <= from) continue;
        if (!preMigrationBackup(d.file, kMigrations[i].id)) DebugLog::warn("database: no backup before the migration");
        break;
    }
    for (int i = 0; i < kMigrationCount; ++i) {
        const Migration &m = kMigrations[i];
        if (m.version <= from) continue;
        Transaction transaction(d);
        if (!transaction.ok() || !exec(d, m.sql)) return false;
        Statement(d, "INSERT OR REPLACE INTO tbl_migration (mig_id, mig_applied_at) VALUES (?, ?)").text(m.id).number(std::time(nullptr)).run();
        // The version is a number of our own list, not input: PRAGMA takes no bound value.
        if (!exec(d, ("PRAGMA user_version = " + std::to_string(m.version)).c_str()) || !transaction.commit()) return false;
        DebugLog::info(std::string("database: migration ") + m.id);
    }
    return true;
}

struct FileLock {
    int fd;
    explicit FileLock(const std::string &file) : fd(::open(file.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644)) { if (fd >= 0) flock(fd, LOCK_EX); }
    ~FileLock() { if (fd >= 0) ::close(fd); }
    FileLock(const FileLock &) = delete;
};

// A file of a revision this program does not migrate is renamed (kept), so that a new one is built in its place.
bool setAsideOld(const std::string &file) {
    if (access(file.c_str(), F_OK) != 0) return true;
    int version = 0;
    {
        Database old;
        if (sqlite3_open(file.c_str(), &old.handle) != SQLITE_OK) return true;   // open() reports it
        sqlite3_busy_timeout(old.handle, 5000);
        version = schemaVersion(old);
    }   // closing merges the write-ahead log into the file
    if (version <= 0 || version >= kOldestSchemaVersion) return true;
    const std::string aside = file + ".rev" + std::to_string(version);
    if (::rename(file.c_str(), aside.c_str()) != 0) {
        DebugLog::error("database: the old file cannot be set aside");
        return false;
    }
    ::rename((file + "-wal").c_str(), (aside + "-wal").c_str());
    ::unlink((file + "-shm").c_str());
    DebugLog::warn("database: revision " + std::to_string(version) + " set aside as " + aside + ", building a new one");
    return true;
}

}  // namespace

Database *open(const std::string &file) {
    static std::mutex mutex;
    static std::set<std::string> failed;   // said once in the log, however often it is tried again
    static std::map<std::string, std::unique_ptr<Database>> opened;
    std::lock_guard<std::mutex> lock(mutex);
    static std::vector<std::unique_ptr<Database>> replaced;   // kept: another thread may still hold one
    auto it = opened.find(file);
    if (it != opened.end()) {
        struct stat st;
        if (stat(file.c_str(), &st) == 0 && st.st_ino == it->second->inode) return it->second.get();
        replaced.push_back(std::move(it->second));   // deleted or restored under us
        opened.erase(it);
    }
    const size_t slash = file.find_last_of('/');
    if (slash != std::string::npos) mkdir(file.substr(0, slash).c_str(), 0755);
    std::unique_ptr<Database> d(new Database);
    d->file = file;
    // The other process (the API service) opens the same file: only one of them may look at its revision and set it aside.
    const FileLock guard(file + ".lock");
    if (!setAsideOld(file)) return nullptr;
    if (sqlite3_open(file.c_str(), &d->handle) != SQLITE_OK) {
        if (failed.insert(file).second) DebugLog::error("database: cannot open " + file);
        return nullptr;
    }
    sqlite3_busy_timeout(d->handle, 5000);
    // WAL: two processes (GUI and API service) on one file, measured on the card.
    if (!exec(*d, "PRAGMA journal_mode=WAL") || !exec(*d, "PRAGMA synchronous=NORMAL") || !migrate(*d)) return nullptr;
    struct stat st;
    if (stat(file.c_str(), &st) == 0) d->inode = st.st_ino;
    Database *out = d.get();
    opened[file] = std::move(d);
    failed.erase(file);
    return out;
}

int schemaVersion(Database &d) {
    Statement s(d, "PRAGMA user_version");
    return s.row() ? int(s.numberAt(0)) : 0;
}

int supportedSchemaVersion() { return kMigrations[kMigrationCount - 1].version; }

std::string meta(Database &d, const std::string &name) {
    Statement s(d, "SELECT met_value FROM tbl_meta WHERE met_name = ?");
    s.text(name);
    return s.row() ? s.textAt(0) : std::string();
}

bool setMeta(Database &d, const std::string &name, const std::string &value) {
    Transaction transaction(d);
    return transaction.ok() &&
           Statement(d, "INSERT OR REPLACE INTO tbl_meta (met_name, met_value, met_updated_at) VALUES (?, ?, ?)")
               .text(name).text(value).number(std::time(nullptr)).run() &&
           transaction.commit();
}

// The lock is held for the life of the scope; a nested scope is part of the outer one.
Transaction::Transaction(Database &d) : database_(d) {
    database_.mutex.lock();
    open_ = database_.depth > 0 || exec(database_, "BEGIN IMMEDIATE");
    if (open_ && database_.depth == 0) database_.changesBefore = sqlite3_total_changes(database_.handle);
    if (open_) ++database_.depth;
}

Transaction::~Transaction() {
    if (open_ && --database_.depth == 0) exec(database_, "ROLLBACK");
    database_.mutex.unlock();
}

bool Transaction::commit() {
    if (!open_) return false;
    if (database_.depth == 1) {
        // A count of the changes, so that a backup knows whether there is anything new (Backup.cpp).
        if (sqlite3_total_changes(database_.handle) != database_.changesBefore &&
            !exec(database_, "INSERT OR REPLACE INTO tbl_meta (met_name, met_value, met_updated_at) VALUES ('change.seq', "
                             "COALESCE((SELECT CAST(met_value AS INTEGER) FROM tbl_meta WHERE met_name = 'change.seq'), 0) + 1, "
                             "CAST(strftime('%s', 'now') AS INTEGER))"))
            return false;
        if (!exec(database_, "COMMIT")) return false;   // the destructor rolls back
    }
    --database_.depth;
    open_ = false;
    return true;
}

// ---- game list

namespace {

// The rows of one scope of tbl_prop: owner -> name -> value.
std::map<std::string, std::map<std::string, std::string>> propsOf(Database &d, const char *scope) {
    std::map<std::string, std::map<std::string, std::string>> out;
    Statement s(d, "SELECT prp_owner, prp_name, prp_value FROM tbl_prop WHERE prp_scope = ?");
    s.text(scope);
    while (s.row()) out[s.textAt(0)][s.textAt(1)] = s.textAt(2);
    return out;
}

int numberOf(const std::string &text) { return text.empty() ? 0 : std::atoi(text.c_str()); }

// 16 hex digits, random: the id the user's data hangs on.
std::string newId() {
    static std::mt19937_64 random{std::random_device{}() ^ uint64_t(std::time(nullptr)) << 32 ^ uint64_t(getpid())};
    char id[17];
    std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(random()));
    return id;
}

// A full path as (root, path below it); root empty and the path whole when it lies under none.
std::pair<std::string, std::string> split(const std::vector<Root> &roots, const std::string &path) {
    std::pair<std::string, std::string> out("", path);
    size_t best = 0;
    for (size_t i = 0; i < roots.size(); ++i) {
        const std::string &root = roots[i].path;
        if (root.size() > best && path.size() > root.size() + 1 && path.compare(0, root.size(), root) == 0 && path[root.size()] == '/') {
            best = root.size();
            out = {std::to_string(i), path.substr(root.size() + 1)};
        }
    }
    return out;
}

std::string join(const std::vector<Root> &roots, const std::string &rootId, const std::string &path) {
    const size_t i = size_t(numberOf(rootId));
    return rootId.empty() || i >= roots.size() ? path : roots[i].path + "/" + path;
}

std::string gameOfPath(Database &d, const std::vector<Root> &roots, const std::string &path) {
    const std::pair<std::string, std::string> at = split(roots, path);
    if (at.first.empty()) return std::string();
    Statement s(d, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ? LIMIT 1");
    s.text(at.first).text(at.second);
    return s.row() ? s.textAt(0) : std::string();
}

}  // namespace

// The position in the result is the root's number; a number without a drive is an empty entry.
std::vector<Root> roots(Database &d) {
    std::vector<Root> out;
    const auto props = propsOf(d, "root");
    Statement s(d, "SELECT rot_id, rot_probe FROM tbl_root");
    while (s.row()) {
        const std::string id = s.textAt(0);
        const size_t at = size_t(numberOf(id));
        if (out.size() <= at) out.resize(at + 1);
        const auto it = props.find(id);
        out[at] = {it != props.end() && it->second.count("path") ? it->second.at("path") : std::string(), s.textAt(1)};
    }
    return out;
}

// The systems of the last game list, in its order. A system that has left it keeps its row (its games do), without a place in the list.
std::vector<System> systems(Database &d) {
    const auto props = propsOf(d, "system");
    std::map<int, System> ordered;
    Statement s(d, "SELECT sys_key, sys_name, sys_group FROM tbl_system");
    while (s.row()) {
        System sys;
        sys.key = s.textAt(0);
        sys.name = s.textAt(1);
        sys.group = s.textAt(2);
        const auto it = props.find(sys.key);
        if (it == props.end() || !it->second.count("sort")) continue;
        auto value = [&](const char *name) { const auto v = it->second.find(name); return v == it->second.end() ? std::string() : v->second; };
        sys.core = value("core");
        sys.dir = value("dir");
        sys.rootId = numberOf(value("root_id"));
        sys.count = numberOf(value("count"));
        sys.discBased = value("disc_based") == "1";
        ordered[numberOf(value("sort"))] = sys;
    }
    std::vector<System> out;
    for (const auto &entry : ordered) out.push_back(entry.second);
    return out;
}

std::vector<Group> groups(Database &d, const std::string &catalogue) {
    std::vector<Group> out;
    Statement s(d, "SELECT grp_name, grp_count, grp_key FROM tbl_group WHERE grp_catalogue = ? ORDER BY grp_id");
    s.text(catalogue);
    while (s.row()) {
        Group g;
        g.name = s.textAt(0);
        g.count = long(s.numberAt(1));
        g.key = s.textAt(2);
        out.push_back(g);
    }
    return out;
}

namespace {
std::vector<FileRow> groupFiles(Database &d, const std::string &key) {
    std::vector<FileRow> out;
    Statement s(d, "SELECT gpf_rot_id, gpf_path FROM tbl_group_file WHERE gpf_grp_key = ? ORDER BY gpf_sort");
    s.text(key);
    while (s.row()) {
        FileRow row;
        row.rootId = numberOf(s.textAt(0));
        row.path = s.textAt(1);
        out.push_back(row);
    }
    return out;
}
}  // namespace

// The files of a system's list (those that are there) or of a group's.
std::vector<FileRow> files(Database &d, const std::string &listKey) {
    std::vector<FileRow> out;
    Statement s(d, "SELECT f.gfl_rot_id, f.gfl_path FROM tbl_game g JOIN tbl_game_file f ON f.gfl_gam_id = g.gam_id "
                   "WHERE g.gam_sys_key = ? AND f.gfl_state = 'ok' ORDER BY f.gfl_sort");
    s.text(listKey);
    while (s.row()) {
        FileRow row;
        row.rootId = numberOf(s.textAt(0));
        row.path = s.textAt(1);
        out.push_back(row);
    }
    return out.empty() ? groupFiles(d, listKey) : out;
}

namespace {

// The files of one system against the new list. A file that is known keeps its game; a new one joins the game with its title key or
// starts one; one that is gone is marked missing, never deleted (its game may carry what the user did).
bool replaceSystemFiles(Database &d, const std::string &system, const std::vector<FileRow> &rows) {
    struct Known { long long id; int sort; std::string state; bool wanted; };
    std::map<std::pair<std::string, std::string>, Known> known;
    {
        Statement s(d, "SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path, f.gfl_sort, f.gfl_state FROM tbl_game g JOIN tbl_game_file f "
                       "ON f.gfl_gam_id = g.gam_id WHERE g.gam_sys_key = ?");
        s.text(system);
        while (s.row()) known[{s.textAt(1), s.textAt(2)}] = {s.numberAt(0), int(s.numberAt(3)), s.textAt(4), false};
    }
    std::map<std::string, std::string> games;   // title key -> game
    // The names from the files a game already has: one per region its files name (a game is called differently from region to region).
    struct Names { std::set<std::string> regions; int next = 0; };
    std::map<std::string, Names> names;         // by game
    {
        Statement s(d, "SELECT t.gtt_title_key, g.gam_id, t.gtt_source, ifnull(t.gtt_region, ''), t.gtt_seq FROM tbl_game g "
                       "JOIN tbl_game_title t ON t.gtt_gam_id = g.gam_id WHERE g.gam_sys_key = ?");
        s.text(system);
        while (s.row()) {
            Names &n = names[s.textAt(1)];
            n.next = std::max(n.next, int(s.numberAt(4)) + 1);
            if (s.textAt(2) != "scan") continue;
            n.regions.insert(s.textAt(3));
            games.emplace(s.textAt(0), s.textAt(1));
        }
    }
    const long long now = std::time(nullptr);
    Statement update(d, "UPDATE tbl_game_file SET gfl_sort = ?, gfl_state = ? WHERE gfl_id = ?");
    Statement work(d, "INSERT INTO tbl_work (wrk_id, wrk_created_at) VALUES (?, ?)");
    Statement game(d, "INSERT INTO tbl_game (gam_id, gam_sys_key, gam_wrk_id, gam_media_key, gam_created_at) VALUES (?, ?, ?, ?, ?)");
    Statement title(d, "INSERT INTO tbl_game_title (gtt_gam_id, gtt_seq, gtt_source, gtt_region, gtt_title, gtt_title_key) "
                       "VALUES (?, ?, 'scan', NULLIF(?, ''), ?, ?)");
    Statement file(d, "INSERT INTO tbl_game_file (gfl_gam_id, gfl_rot_id, gfl_path, gfl_region, gfl_sort, gfl_state) VALUES (?, ?, ?, NULLIF(?, ''), ?, 'ok')");
    bool ok = true;
    for (size_t i = 0; i < rows.size(); ++i) {
        const FileRow &row = rows[i];
        const std::string rootId = std::to_string(row.rootId);
        const auto it = known.find({rootId, row.path});
        if (it != known.end()) {
            it->second.wanted = true;
            if (it->second.sort != int(i) || it->second.state != "ok") ok = update.number((long long)i).text("ok").number(it->second.id).run() && ok;
            continue;
        }
        const std::string key = row.titleKey.empty() ? row.path : row.titleKey;
        std::string &id = games[key];
        if (id.empty()) {
            id = newId();
            const std::string workId = newId();
            ok = work.text(workId).number(now).run() && ok;
            ok = game.text(id).text(system).text(workId).text(row.mediaKey).number(now).run() && ok;
        }
        Names &named = names[id];
        if (named.regions.insert(row.region).second)
            ok = title.text(id).number(named.next++).text(row.region).text(row.title.empty() ? row.path : row.title).text(key).run() && ok;
        ok = file.text(id).text(rootId).text(row.path).text(row.region).number((long long)i).run() && ok;
    }
    for (const auto &entry : known)
        if (!entry.second.wanted && entry.second.state != "missing")
            ok = update.number(entry.second.sort).text("missing").number(entry.second.id).run() && ok;
    return ok;
}

}  // namespace

bool replaceGameList(Database &d, const GameList &input, const Progress &progress) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    bool ok = true;

    // A drive keeps its number from one list to the next (files and list entries refer to it): by path and probe, else by probe.
    const std::vector<Root> oldRoots = roots(d);
    std::vector<int> number(input.roots.size(), -1);
    std::set<int> taken;
    for (int pass = 0; pass < 3; ++pass)
        for (size_t i = 0; i < input.roots.size(); ++i) {
            const Root &root = input.roots[i];
            if (number[i] >= 0 || root.path.empty()) continue;
            for (size_t j = 0; j < oldRoots.size(); ++j) {
                if (taken.count(int(j)) || oldRoots[j].path.empty()) continue;
                const bool samePath = oldRoots[j].path == root.path, sameProbe = !root.probe.empty() && oldRoots[j].probe == root.probe;
                if (pass == 0 ? samePath && oldRoots[j].probe == root.probe : pass == 1 ? sameProbe : samePath) {
                    number[i] = int(j);
                    taken.insert(int(j));
                    break;
                }
            }
        }
    int next = int(oldRoots.size());
    for (size_t i = 0; i < input.roots.size(); ++i)
        if (number[i] < 0 && !input.roots[i].path.empty()) number[i] = next++;
    auto stable = [&](int rootId) { return rootId >= 0 && size_t(rootId) < number.size() && number[rootId] >= 0 ? number[rootId] : rootId; };

    for (size_t i = 0; i < input.roots.size(); ++i) {
        if (number[i] < 0) continue;
        const std::string id = std::to_string(number[i]);
        const size_t at = size_t(number[i]);
        if (at < oldRoots.size() && oldRoots[at].path == input.roots[i].path && oldRoots[at].probe == input.roots[i].probe) continue;
        ok = Statement(d, "INSERT OR REPLACE INTO tbl_root (rot_id, rot_probe) VALUES (?, ?)").text(id).text(input.roots[i].probe).run() && ok;
        ok = setProp(d, "root", id, "path", input.roots[i].path) && ok;
    }

    const auto oldProps = propsOf(d, "system");
    std::set<std::string> listed;
    Statement system(d, "INSERT INTO tbl_system (sys_key, sys_name, sys_group) VALUES (?, ?, ?) ON CONFLICT (sys_key) DO UPDATE SET "
                        "sys_name = excluded.sys_name, sys_group = excluded.sys_group WHERE sys_name IS NOT excluded.sys_name OR sys_group IS NOT excluded.sys_group");
    for (size_t i = 0; i < input.systems.size(); ++i) {
        const System &s = input.systems[i];
        listed.insert(s.key);
        ok = system.text(s.key).text(s.name).text(s.group).run() && ok;
        const std::map<std::string, std::string> wanted = {{"core", s.core}, {"dir", s.dir}, {"root_id", std::to_string(stable(s.rootId))},
                                                           {"count", std::to_string(s.count)}, {"disc_based", s.discBased ? "1" : "0"}, {"sort", std::to_string(i)}};
        const auto old = oldProps.find(s.key);
        for (const auto &value : wanted) {
            const std::string before = old != oldProps.end() && old->second.count(value.first) ? old->second.at(value.first) : std::string();
            if (before != value.second) ok = setProp(d, "system", s.key, value.first, value.second) && ok;
        }
    }
    for (const auto &old : oldProps)
        if (!listed.count(old.first)) {
            ok = setProp(d, "system", old.first, "sort", "") && ok;
            ok = replaceSystemFiles(d, old.first, {}) && ok;
        }

    std::map<std::string, std::vector<Group>> oldGroups;
    {
        Statement s(d, "SELECT grp_catalogue, grp_name, grp_count, grp_key FROM tbl_group ORDER BY grp_id");
        while (s.row()) {
            Group g;
            g.name = s.textAt(1);
            g.count = long(s.numberAt(2));
            g.key = s.textAt(3);
            oldGroups[s.textAt(0)].push_back(g);
        }
    }
    bool sameGroups = true;
    size_t filled = 0;
    for (const auto &catalogue : input.groups) {
        if (catalogue.second.empty()) continue;
        ++filled;
        const auto it = oldGroups.find(catalogue.first);
        sameGroups = sameGroups && it != oldGroups.end() && it->second.size() == catalogue.second.size() &&
                     std::equal(it->second.begin(), it->second.end(), catalogue.second.begin(),
                                [](const Group &a, const Group &b) { return a.name == b.name && a.count == b.count && a.key == b.key; });
    }
    if (!sameGroups || filled != oldGroups.size()) {
        ok = Statement(d, "DELETE FROM tbl_group").run() && ok;
        Statement insert(d, "INSERT INTO tbl_group (grp_catalogue, grp_name, grp_count, grp_key) VALUES (?, ?, ?, ?)");
        for (const auto &catalogue : input.groups)
            for (const Group &g : catalogue.second) ok = insert.text(catalogue.first).text(g.name).number(g.count).text(g.key).run() && ok;
    }

    // The file lists, one by one: an unchanged one writes nothing.
    std::set<std::string> groupKeys;
    for (const auto &catalogue : input.groups)
        for (const Group &g : catalogue.second) groupKeys.insert(g.key);
    std::vector<std::string> stored;
    {
        Statement s(d, "SELECT DISTINCT gpf_grp_key FROM tbl_group_file");
        while (s.row()) stored.push_back(s.textAt(0));
    }
    Statement remove(d, "DELETE FROM tbl_group_file WHERE gpf_grp_key = ?");
    for (const std::string &key : stored)
        if (!groupKeys.count(key)) ok = remove.text(key).run() && ok;
    Statement insert(d, "INSERT INTO tbl_group_file (gpf_grp_key, gpf_sort, gpf_rot_id, gpf_path) VALUES (?, ?, ?, ?)");
    size_t total = 0, done = 0;
    for (const auto &entry : input.lists) total += entry.second.size();
    for (const auto &entry : input.lists) {
        if (progress && total) progress(float(done) / float(total));
        done += entry.second.size();
        std::vector<FileRow> rows = entry.second;
        for (FileRow &row : rows) row.rootId = stable(row.rootId);
        if (listed.count(entry.first)) {
            ok = replaceSystemFiles(d, entry.first, rows) && ok;
        } else if (groupKeys.count(entry.first)) {
            if (groupFiles(d, entry.first) == rows) continue;
            ok = remove.text(entry.first).run() && ok;
            for (size_t i = 0; i < rows.size(); ++i)
                ok = insert.text(entry.first).number((long long)i).text(std::to_string(rows[i].rootId)).text(rows[i].path).run() && ok;
        }
    }

    // Entries of lists whose file the list now knows get their game.
    const std::vector<Root> now = roots(d);
    std::vector<std::pair<long long, std::string>> found;
    {
        Statement s(d, "SELECT lse_id, lse_rot_id, lse_path FROM tbl_list_entry WHERE lse_gam_id IS NULL");
        while (s.row()) {
            const std::string id = gameOfPath(d, now, join(now, s.textAt(1), s.textAt(2)));
            if (!id.empty()) found.push_back({s.numberAt(0), id});
        }
    }
    Statement link(d, "UPDATE tbl_list_entry SET lse_gam_id = ? WHERE lse_id = ?");
    for (const auto &entry : found) ok = link.text(entry.second).number(entry.first).run() && ok;
    return ok && transaction.commit();
}

// ---- the user's lists

namespace {
std::vector<Entry> entriesUnder(Database &d, const std::vector<Root> &roots, const std::string &listId) {
    std::vector<Entry> out;
    Statement s(d, "SELECT lse_sys_key, lse_rot_id, lse_path, lse_name FROM tbl_list_entry WHERE lse_lst_id = ? ORDER BY lse_id");
    s.text(listId);
    while (s.row()) out.push_back({s.textAt(0), join(roots, s.textAt(1), s.textAt(2)), s.textAt(3)});
    return out;
}
}  // namespace

std::vector<Entry> entries(Database &d, const std::string &listId) { return entriesUnder(d, roots(d), listId); }

std::vector<List> lists(Database &d, const std::string &kind) {
    std::vector<List> out;
    {
        Statement s(d, "SELECT lst_id, lst_name FROM tbl_list WHERE lst_kind = ?");
        s.text(kind);
        while (s.row()) out.push_back({s.textAt(0), kind, s.textAt(1), "", {}});
    }
    const std::vector<Root> under = roots(d);
    for (List &list : out) {
        list.icon = prop(d, "list", list.id, "icon");
        list.entries = entriesUnder(d, under, list.id);
    }
    return out;
}

// Writes only what differs: the stored entries that are still wanted, in their order, stay; the others go; what is new is added behind them.
// A favorite added or removed is one row, not the whole list.
bool writeList(Database &d, const List &list) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    const std::vector<Root> under = roots(d);
    bool ok = Statement(d, "INSERT OR REPLACE INTO tbl_list (lst_id, lst_kind, lst_name) VALUES (?, ?, ?)")
                  .text(list.id).text(list.kind).text(list.name).run();
    ok = setProp(d, "list", list.id, "icon", list.icon) && ok;
    size_t kept = 0;
    std::vector<long long> gone;
    {
        Statement s(d, "SELECT lse_id, lse_sys_key, lse_rot_id, lse_path, lse_name FROM tbl_list_entry WHERE lse_lst_id = ? ORDER BY lse_id");
        s.text(list.id);
        while (s.row()) {
            if (kept < list.entries.size() && s.textAt(1) == list.entries[kept].system && join(under, s.textAt(2), s.textAt(3)) == list.entries[kept].path &&
                s.textAt(4) == list.entries[kept].name)
                ++kept;
            else
                gone.push_back(s.numberAt(0));
        }
    }
    Statement remove(d, "DELETE FROM tbl_list_entry WHERE lse_id = ?");
    for (long long id : gone) ok = remove.number(id).run() && ok;
    Statement insert(d, "INSERT INTO tbl_list_entry (lse_lst_id, lse_gam_id, lse_sys_key, lse_rot_id, lse_path, lse_name) "
                        "VALUES (?, NULLIF(?, ''), ?, NULLIF(?, ''), ?, ?)");
    for (size_t i = kept; i < list.entries.size(); ++i) {
        const Entry &e = list.entries[i];
        const std::pair<std::string, std::string> at = split(under, e.path);
        ok = insert.text(list.id).text(gameOfPath(d, under, e.path)).text(e.system).text(at.first).text(at.second).text(e.name).run() && ok;
    }
    return ok && transaction.commit();
}

bool removeList(Database &d, const std::string &listId) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    bool ok = Statement(d, "DELETE FROM tbl_list_entry WHERE lse_lst_id = ?").text(listId).run();
    ok = setProp(d, "list", listId, "icon", "") && ok;
    ok = Statement(d, "DELETE FROM tbl_list WHERE lst_id = ?").text(listId).run() && ok;
    return ok && transaction.commit();
}

// A version choice is the preferred file of a game (with the names the choice was made under). A file no game list knows is kept under
// the system and title, scope "version".
std::vector<VersionRow> versionChoices(Database &d) {
    std::vector<VersionRow> out;
    for (auto &game : propsOf(d, "game"))
        if (game.second.count("preferred_file"))
            out.push_back({game.second["preferred_system"], game.second["preferred_title"], game.second["preferred_file"]});
    Statement s(d, "SELECT prp_owner, prp_name, prp_value FROM tbl_prop WHERE prp_scope = 'version'");
    while (s.row()) out.push_back({s.textAt(0), s.textAt(1), s.textAt(2)});
    return out;
}

bool setVersionChoice(Database &d, const VersionRow &row) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    const std::string id = gameOfPath(d, roots(d), row.path);
    bool ok = true;
    for (auto &game : propsOf(d, "game"))
        if (game.first != id && game.second["preferred_system"] == row.system && game.second["preferred_title"] == row.title)
            for (const char *name : {"preferred_file", "preferred_system", "preferred_title"}) ok = setProp(d, "game", game.first, name, "") && ok;
    if (id.empty()) {
        ok = setProp(d, "version", row.system, row.title, row.path) && ok;
    } else {
        ok = setProp(d, "version", row.system, row.title, "") && ok;
        ok = setProp(d, "game", id, "preferred_file", row.path) && ok;
        ok = setProp(d, "game", id, "preferred_system", row.system) && ok;
        ok = setProp(d, "game", id, "preferred_title", row.title) && ok;
    }
    return ok && transaction.commit();
}

// ---- settings, keys and properties

bool values(Database &d, Store store, const std::string &prefix, std::map<std::string, std::string> &out) {
    Lock lock(d.mutex);
    out.clear();
    sqlite3_stmt *s = nullptr;
    const char *sql = store == Store::Options
        ? "SELECT opt_name, opt_text_value FROM tbl_gui_option WHERE substr(opt_name, 1, length(?1)) = ?1 AND opt_text_value IS NOT NULL"
        : "SELECT sct_name, sct_text_value FROM tbl_gui_secret WHERE substr(sct_name, 1, length(?1)) = ?1 AND sct_text_value IS NOT NULL";
    int result = sqlite3_prepare_v2(d.handle, sql, -1, &s, nullptr);
    if (result == SQLITE_OK) {
        sqlite3_bind_text(s, 1, prefix.data(), int(prefix.size()), SQLITE_TRANSIENT);
        while ((result = sqlite3_step(s)) == SQLITE_ROW)
            out[reinterpret_cast<const char *>(sqlite3_column_text(s, 0))] =
                std::string(reinterpret_cast<const char *>(sqlite3_column_text(s, 1)), size_t(sqlite3_column_bytes(s, 1)));
    }
    sqlite3_finalize(s);
    if (result != SQLITE_DONE) DebugLog::error(std::string("database: ") + sqlite3_errmsg(d.handle));
    return result == SQLITE_DONE;
}

namespace {
bool writeValue(Database &d, Store store, const std::string &name, const std::string &value) {
    const bool options = store == Store::Options;
    return Statement(d, options ? "INSERT INTO tbl_gui_option (opt_name, opt_text_value) VALUES (?, ?) ON CONFLICT (opt_name) DO UPDATE SET opt_text_value = excluded.opt_text_value, opt_json_value = NULL"
                                : "INSERT INTO tbl_gui_secret (sct_name, sct_text_value) VALUES (?, ?) ON CONFLICT (sct_name) DO UPDATE SET sct_text_value = excluded.sct_text_value, sct_json_value = NULL")
        .text(name).text(value).run();
}

bool removeValue(Database &d, Store store, const std::string &name) {
    return Statement(d, store == Store::Options ? "DELETE FROM tbl_gui_option WHERE opt_name = ?" : "DELETE FROM tbl_gui_secret WHERE sct_name = ?")
        .text(name).run();
}
}  // namespace

bool replaceValues(Database &d, Store store, const std::string &prefix, const std::map<std::string, std::string> &entries) {
    Transaction transaction(d);
    std::map<std::string, std::string> before;
    if (!transaction.ok() || !values(d, store, prefix, before)) return false;
    for (const auto &old : before)
        if (!entries.count(old.first) && !removeValue(d, store, old.first)) return false;
    for (const auto &entry : entries) {
        const auto old = before.find(entry.first);
        if (old != before.end() && old->second == entry.second) continue;
        if (!writeValue(d, store, entry.first, entry.second)) return false;
    }
    return transaction.commit();
}

bool setValue(Database &d, Store store, const std::string &name, const std::string &value) {
    Transaction transaction(d);
    std::map<std::string, std::string> before;
    if (!transaction.ok() || !values(d, store, name, before)) return false;
    const auto old = before.find(name);
    if (value.empty()) {
        if (old != before.end() && !removeValue(d, store, name)) return false;
    } else if (old == before.end() || old->second != value) {
        if (!writeValue(d, store, name, value)) return false;
    }
    return transaction.commit();
}

std::string prop(Database &d, const std::string &scope, const std::string &owner, const std::string &name) {
    Statement s(d, "SELECT prp_value FROM tbl_prop WHERE prp_scope = ? AND prp_owner = ? AND prp_name = ?");
    s.text(scope).text(owner).text(name);
    return s.row() ? s.textAt(0) : std::string();
}

bool setProp(Database &d, const std::string &scope, const std::string &owner, const std::string &name, const std::string &value) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    if (prop(d, scope, owner, name) != value) {
        const bool ok = value.empty()
            ? Statement(d, "DELETE FROM tbl_prop WHERE prp_scope = ? AND prp_owner = ? AND prp_name = ?").text(scope).text(owner).text(name).run()
            : Statement(d, "INSERT OR REPLACE INTO tbl_prop (prp_scope, prp_owner, prp_name, prp_value) VALUES (?, ?, ?, ?)").text(scope).text(owner).text(name).text(value).run();
        if (!ok) return false;
    }
    return transaction.commit();
}

}  // namespace db
