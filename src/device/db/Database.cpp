#include "Database.h"

#include <algorithm>
#include <ctime>
#include <memory>
#include <mutex>
#include <sys/stat.h>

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

}  // namespace

Database *open(const std::string &file) {
    static std::mutex mutex;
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
    if (sqlite3_open(file.c_str(), &d->handle) != SQLITE_OK) {
        DebugLog::error("database: cannot open " + file);
        return nullptr;
    }
    sqlite3_busy_timeout(d->handle, 5000);
    // WAL: two processes (GUI and API service) on one file, measured on the card.
    if (!exec(*d, "PRAGMA journal_mode=WAL") || !exec(*d, "PRAGMA synchronous=NORMAL") || !migrate(*d)) return nullptr;
    struct stat st;
    if (stat(file.c_str(), &st) == 0) d->inode = st.st_ino;
    Database *out = d.get();
    opened[file] = std::move(d);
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

std::vector<Root> roots(Database &d) {
    std::vector<Root> out;
    Statement s(d, "SELECT rot_id, rot_path, rot_probe FROM tbl_root ORDER BY rot_id");
    while (s.row()) {
        const size_t id = size_t(s.numberAt(0));
        if (out.size() <= id) out.resize(id + 1);
        out[id] = {s.textAt(1), s.textAt(2)};
    }
    return out;
}

std::vector<System> systems(Database &d) {
    std::vector<System> out;
    Statement s(d, "SELECT sys_key, sys_name, sys_group, sys_core, sys_disc_based, sys_count, sys_rot_id, sys_dir FROM tbl_system ORDER BY sys_sort");
    while (s.row()) {
        System sys;
        sys.key = s.textAt(0);
        sys.name = s.textAt(1);
        sys.group = s.textAt(2);
        sys.core = s.textAt(3);
        sys.discBased = s.numberAt(4) != 0;
        sys.count = long(s.numberAt(5));
        sys.rootId = int(s.numberAt(6));
        sys.dir = s.textAt(7);
        out.push_back(sys);
    }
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

std::vector<FileRow> files(Database &d, const std::string &listKey) {
    std::vector<FileRow> out;
    Statement s(d, "SELECT gfl_rot_id, gfl_path FROM tbl_game_file WHERE gfl_list = ? ORDER BY gfl_sort");
    s.text(listKey);
    while (s.row()) {
        FileRow row;
        row.rootId = int(s.numberAt(0));
        row.path = s.textAt(1);
        out.push_back(row);
    }
    return out;
}

bool replaceGameList(Database &d, const GameList &list) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    bool ok = true;

    // Roots, systems and groups are a handful of rows: rewritten only when one differs.
    const std::vector<Root> oldRoots = roots(d);
    bool sameRoots = oldRoots.size() == list.roots.size();
    for (size_t i = 0; sameRoots && i < oldRoots.size(); ++i) sameRoots = oldRoots[i].path == list.roots[i].path && oldRoots[i].probe == list.roots[i].probe;
    if (!sameRoots) {
        ok = Statement(d, "DELETE FROM tbl_root").run() && ok;
        Statement insert(d, "INSERT INTO tbl_root (rot_id, rot_path, rot_probe) VALUES (?, ?, ?)");
        for (size_t i = 0; i < list.roots.size(); ++i) ok = insert.number((long long)i).text(list.roots[i].path).text(list.roots[i].probe).run() && ok;
    }

    const std::vector<System> oldSystems = systems(d);
    bool sameSystems = oldSystems.size() == list.systems.size();
    for (size_t i = 0; sameSystems && i < oldSystems.size(); ++i) {
        const System &a = oldSystems[i], &b = list.systems[i];
        sameSystems = a.key == b.key && a.name == b.name && a.group == b.group && a.core == b.core && a.dir == b.dir && a.rootId == b.rootId &&
                      a.count == b.count && a.discBased == b.discBased;
    }
    if (!sameSystems) {
        ok = Statement(d, "DELETE FROM tbl_system").run() && ok;
        Statement insert(d, "INSERT OR REPLACE INTO tbl_system (sys_key, sys_name, sys_group, sys_core, sys_disc_based, sys_count, sys_rot_id, sys_dir, sys_sort) "
                            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
        for (size_t i = 0; i < list.systems.size(); ++i) {
            const System &s = list.systems[i];
            ok = insert.text(s.key).text(s.name).text(s.group).text(s.core).number(s.discBased ? 1 : 0).number(s.count).number(s.rootId)
                     .text(s.dir).number((long long)i).run() && ok;
        }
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
    for (const auto &catalogue : list.groups) {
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
        for (const auto &catalogue : list.groups)
            for (const Group &g : catalogue.second) ok = insert.text(catalogue.first).text(g.name).number(g.count).text(g.key).run() && ok;
    }

    // The file lists, one by one: an unchanged system writes nothing.
    std::vector<std::string> stored;
    {
        Statement s(d, "SELECT DISTINCT gfl_list FROM tbl_game_file");
        while (s.row()) stored.push_back(s.textAt(0));
    }
    Statement remove(d, "DELETE FROM tbl_game_file WHERE gfl_list = ?");
    for (const std::string &key : stored)
        if (!list.lists.count(key)) ok = remove.text(key).run() && ok;
    Statement insert(d, "INSERT INTO tbl_game_file (gfl_list, gfl_sort, gfl_rot_id, gfl_path) VALUES (?, ?, ?, ?)");
    for (const auto &entry : list.lists) {
        if (files(d, entry.first) == entry.second) continue;
        ok = remove.text(entry.first).run() && ok;
        for (size_t i = 0; i < entry.second.size(); ++i)
            ok = insert.text(entry.first).number((long long)i).number(entry.second[i].rootId).text(entry.second[i].path).run() && ok;
    }
    return ok && transaction.commit();
}

// ---- the user's lists

std::vector<Entry> entries(Database &d, const std::string &listId) {
    std::vector<Entry> out;
    Statement s(d, "SELECT lse_sys_key, lse_path, lse_name FROM tbl_list_entry WHERE lse_lst_id = ? ORDER BY lse_id");
    s.text(listId);
    while (s.row()) out.push_back({s.textAt(0), s.textAt(1), s.textAt(2)});
    return out;
}

std::vector<List> lists(Database &d, const std::string &kind) {
    std::vector<List> out;
    {
        Statement s(d, "SELECT lst_id, lst_name, lst_icon FROM tbl_list WHERE lst_kind = ?");
        s.text(kind);
        while (s.row()) out.push_back({s.textAt(0), kind, s.textAt(1), s.textAt(2), {}});
    }
    for (List &list : out) list.entries = entries(d, list.id);
    return out;
}

// Writes only what differs: the stored entries that are still wanted, in their order, stay; the others go; what is new is added behind them.
// A favorite added or removed is one row, not the whole list.
bool writeList(Database &d, const List &list) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    bool ok = Statement(d, "INSERT OR REPLACE INTO tbl_list (lst_id, lst_kind, lst_name, lst_icon) VALUES (?, ?, ?, ?)")
                  .text(list.id).text(list.kind).text(list.name).text(list.icon).run();
    size_t kept = 0;
    std::vector<long long> gone;
    {
        Statement s(d, "SELECT lse_id, lse_sys_key, lse_path, lse_name FROM tbl_list_entry WHERE lse_lst_id = ? ORDER BY lse_id");
        s.text(list.id);
        while (s.row()) {
            if (kept < list.entries.size() && s.textAt(1) == list.entries[kept].system && s.textAt(2) == list.entries[kept].path &&
                s.textAt(3) == list.entries[kept].name)
                ++kept;
            else
                gone.push_back(s.numberAt(0));
        }
    }
    Statement remove(d, "DELETE FROM tbl_list_entry WHERE lse_id = ?");
    for (long long id : gone) ok = remove.number(id).run() && ok;
    Statement insert(d, "INSERT INTO tbl_list_entry (lse_lst_id, lse_sys_key, lse_path, lse_name) VALUES (?, ?, ?, ?)");
    for (size_t i = kept; i < list.entries.size(); ++i) {
        const Entry &e = list.entries[i];
        ok = insert.text(list.id).text(e.system).text(e.path).text(e.name).run() && ok;
    }
    return ok && transaction.commit();
}

bool removeList(Database &d, const std::string &listId) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    bool ok = Statement(d, "DELETE FROM tbl_list_entry WHERE lse_lst_id = ?").text(listId).run();
    ok = Statement(d, "DELETE FROM tbl_list WHERE lst_id = ?").text(listId).run() && ok;
    return ok && transaction.commit();
}

// A version choice is a property: scope "version", owner the system, name the title.
std::vector<VersionRow> versionChoices(Database &d) {
    std::vector<VersionRow> out;
    Statement s(d, "SELECT prp_owner, prp_name, prp_value FROM tbl_prop WHERE prp_scope = 'version'");
    while (s.row()) out.push_back({s.textAt(0), s.textAt(1), s.textAt(2)});
    return out;
}

bool setVersionChoice(Database &d, const VersionRow &row) {
    Transaction transaction(d);
    return transaction.ok() &&
           Statement(d, "INSERT OR REPLACE INTO tbl_prop (prp_scope, prp_owner, prp_name, prp_value) VALUES ('version', ?, ?, ?)")
               .text(row.system).text(row.title).text(row.path).run() &&
           transaction.commit();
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
