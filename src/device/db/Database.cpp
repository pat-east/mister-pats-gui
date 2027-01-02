#include "Database.h"
#include "../CoreIndex.h"
#include "../RomId.h"
#include "../SystemCatalog.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <sys/stat.h>
#include <memory>
#include <mutex>
#include <set>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Backup.h"
#include "DebugLog.h"
#include "Migrations.h"
#include "Statement.h"

namespace db {

namespace {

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

BeforeSetAside beforeSetAside = nullptr;

// A file of a revision this program does not migrate is renamed (kept), so that a new one is built in its place.
bool setAsideOld(const std::string &file) {
    if (access(file.c_str(), F_OK) != 0) return true;
    int version = 0;
    {
        Database old;
        if (sqlite3_open(file.c_str(), &old.handle) != SQLITE_OK) return true;   // open() reports it
        sqlite3_busy_timeout(old.handle, 5000);
        version = schemaVersion(old);
        if (version > 0 && version < kOldestSchemaVersion && beforeSetAside) {
            old.file = file;
            beforeSetAside(old, file);
        }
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

constexpr const char *kMinWriter = "schema.min_writer";

bool tooNew(Database &d) {
    {
        Statement s(d, "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'tbl_meta'");
        if (!s.row()) return false;
    }
    Statement s(d, "SELECT met_value FROM tbl_meta WHERE met_name = ?");
    s.text(kMinWriter);
    return s.row() && std::atoi(s.textAt(0).c_str()) > supportedSchemaVersion();
}

}  // namespace

void onSetAside(BeforeSetAside hook) { beforeSetAside = hook; }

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
    // Another writer is waited for, however long: writing a scanned list takes tens of seconds with a large library, and no change may be lost to it.
    sqlite3_busy_timeout(d->handle, 5 * 60 * 1000);
    // A file a newer release needs its own writers for is left alone (docs/DATABASE.md, 7): the caller uses its fallback.
    if (tooNew(*d)) {
        if (failed.insert(file).second) DebugLog::error("database: written for a newer release, not used");
        return nullptr;
    }
    // WAL: two processes (GUI and API service) on one file, measured on the card.
    if (!exec(*d, "PRAGMA journal_mode=WAL") || !exec(*d, "PRAGMA synchronous=NORMAL") || !migrate(*d)) return nullptr;
    // The oldest program that may write this file. A step that changes what existing rows mean raises it.
    if (meta(*d, kMinWriter).empty() && !setMeta(*d, kMinWriter, std::to_string(kOldestSchemaVersion))) return nullptr;
    struct stat st;
    if (stat(file.c_str(), &st) == 0) d->inode = st.st_ino;
    Database *out = d.get();
    opened[file] = std::move(d);
    failed.erase(file);
    return out;
}

std::string changeStamp(Database &d) {
    Statement s(d, "PRAGMA data_version");
    const long long version = s.row() ? s.numberAt(0) : 0;
    return std::to_string(static_cast<unsigned long long>(d.inode)) + ":" + std::to_string(version);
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
Transaction::Transaction(Database &d, bool durable) : database_(d) {
    database_.mutex.lock();
    // Cannot be changed once a transaction has begun.
    durable_ = durable && database_.depth == 0 && exec(database_, "PRAGMA synchronous=FULL");
    open_ = database_.depth > 0 || exec(database_, "BEGIN IMMEDIATE");
    if (open_ && database_.depth == 0) database_.changesBefore = sqlite3_total_changes(database_.handle);
    if (open_) ++database_.depth;
}

Transaction::~Transaction() {
    if (open_ && --database_.depth == 0) exec(database_, "ROLLBACK");
    if (durable_) exec(database_, "PRAGMA synchronous=NORMAL");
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
        if (durable_) ++database_.durable;
    }
    --database_.depth;
    open_ = false;
    return true;
}

long durableCommits(Database &d) { return d.durable; }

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

// 16 hex digits out of what a game is made of (FNV-1a, 64 bit), so the same ROMs give the same id on every device and after the database
// was built anew. Never drawn at random, never from a path.
std::string hashId(const std::string &text) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : text) { h ^= c; h *= 1099511628211ULL; }
    char id[17];
    std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(h));
    return id;
}

}  // namespace

// The id of a new game of `system`: from `of` (its smallest ROM id, or its title where no file is read). Taken already (two games the
// user told apart can hold the same ROM): the next one in line.
std::string gameIdFor(Database &d, const std::string &system, const std::string &of) {
    for (int n = 0;; ++n) {
        // The system without how this user's folder is written.
        const std::string id = hashId(CoreIndex::normalise(SystemCatalog::keyFor(system)) + "\n" + of + (n ? "\n" + std::to_string(n) : std::string()));
        Statement s(d, "SELECT 1 FROM tbl_game WHERE gam_id = ?");
        s.text(id);
        if (!s.row()) return id;
    }
}

namespace {

// The game `from` gets the id `to`: everything that hangs on it moves along.
bool renameGame(Database &d, const std::string &from, const std::string &to) {
    bool ok = Statement(d, "INSERT OR IGNORE INTO tbl_work (wrk_id, wrk_created_at) SELECT ?1, wrk_created_at FROM tbl_work WHERE wrk_id = ?2")
                  .text(to).text(from).run();
    ok = Statement(d, "UPDATE tbl_game SET gam_wrk_id = ?1 WHERE gam_wrk_id = ?2").text(to).text(from).run() && ok;
    ok = Statement(d, "DELETE FROM tbl_work WHERE wrk_id = ?").text(from).run() && ok;
    for (const char *sql : {"UPDATE tbl_game SET gam_id = ?1 WHERE gam_id = ?2", "UPDATE tbl_game_title SET gtt_gam_id = ?1 WHERE gtt_gam_id = ?2",
                            "UPDATE tbl_game_file SET gfl_gam_id = ?1 WHERE gfl_gam_id = ?2", "UPDATE tbl_game_field SET gfd_gam_id = ?1 WHERE gfd_gam_id = ?2",
                            "UPDATE tbl_game_ref SET grf_gam_id = ?1 WHERE grf_gam_id = ?2", "UPDATE tbl_game_media SET gmd_gam_id = ?1 WHERE gmd_gam_id = ?2",
                            "UPDATE tbl_game_edit SET ged_gam_id = ?1 WHERE ged_gam_id = ?2", "UPDATE tbl_source_part SET spt_gam_id = ?1 WHERE spt_gam_id = ?2",
                            "UPDATE tbl_source_field SET sfl_gam_id = ?1 WHERE sfl_gam_id = ?2", "UPDATE tbl_list_entry SET lse_gam_id = ?1 WHERE lse_gam_id = ?2",
                            "UPDATE tbl_prop SET prp_owner = ?1 WHERE prp_scope = 'game' AND prp_owner = ?2"})
        ok = Statement(d, sql).text(to).text(from).run() && ok;
    for (const char *sql : {"UPDATE tbl_prop SET prp_value = ?1 WHERE prp_scope = 'game' AND prp_name = 'merged_into' AND prp_value = ?2",
                            "UPDATE tbl_game_edit SET ged_old_value = ?1 WHERE ged_old_value = ?2 AND (ged_field = 'op' OR ged_field LIKE 'file:%')",
                            "UPDATE tbl_game_edit SET ged_new_value = ?1 WHERE ged_new_value = ?2 AND (ged_field = 'created' OR ged_field LIKE 'file:%')"})
        ok = Statement(d, sql).text(to).text(from).run() && ok;
    return ok;
}

}  // namespace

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

namespace {

std::string gameOfPath(Database &d, const std::vector<Root> &roots, const std::string &path) {
    const std::pair<std::string, std::string> at = split(roots, path);
    if (at.first.empty()) return std::string();
    Statement s(d, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ? LIMIT 1");
    s.text(at.first).text(at.second);
    return s.row() ? s.textAt(0) : std::string();
}

// The file's row and game; false when the database does not have the file.
bool fileOfPath(Database &d, const std::string &path, long long &file, std::string &game) {
    const std::pair<std::string, std::string> at = split(roots(d), path);
    if (at.first.empty()) return false;
    Statement s(d, "SELECT gfl_id, gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ? LIMIT 1");
    s.text(at.first).text(at.second);
    if (!s.row()) return false;
    file = s.numberAt(0);
    game = s.textAt(1);
    return true;
}

}  // namespace

bool coverOf(Database &d, const std::string &path, Cover &out) {
    Lock lock(d.mutex);
    long long file = 0;
    std::string game;
    if (!fileOfPath(d, path, file, game)) return false;
    Statement s(d, "SELECT gmd_source, gmd_region, gmd_chosen FROM tbl_game_media WHERE gmd_kind = 'boxart' AND gmd_seq = ?");
    s.number(file);
    if (!s.row()) return false;
    out = {s.textAt(0), s.textAt(1), s.numberAt(2) != 0};
    return true;
}

// One row per game file: gmd_seq is the file's id, so that games merged later do not collide.
bool setCover(Database &d, const std::string &path, const Cover &cover) {
    Transaction transaction(d, true);
    long long file = 0;
    std::string game;
    if (!transaction.ok() || !fileOfPath(d, path, file, game)) return false;
    bool ok = Statement(d, "DELETE FROM tbl_game_media WHERE gmd_kind = 'boxart' AND gmd_seq = ?").number(file).run();
    ok = Statement(d, "INSERT INTO tbl_game_media (gmd_gam_id, gmd_kind, gmd_seq, gmd_source, gmd_region, gmd_chosen) VALUES (?, 'boxart', ?, ?, ?, ?)")
             .text(game).number(file).text(cover.source).text(cover.region).number(cover.chosen ? 1 : 0).run() && ok;
    for (const char *region : {"eu", "us", "jp"}) ok = setProp(d, "cover_none", std::to_string(file), region, "") && ok;
    return ok && transaction.commit();
}

bool coverNoneSince(Database &d, const std::string &path, const std::string &region, long long since) {
    Lock lock(d.mutex);
    long long file = 0;
    std::string game;
    if (!fileOfPath(d, path, file, game)) return false;
    const std::string at = prop(d, "cover_none", std::to_string(file), region);
    return !at.empty() && std::atoll(at.c_str()) >= since;
}

bool setCoverNone(Database &d, const std::string &path, const std::string &region, long long when) {
    Lock lock(d.mutex);
    long long file = 0;
    std::string game;
    if (!fileOfPath(d, path, file, game)) return false;
    return setProp(d, "cover_none", std::to_string(file), region, std::to_string(when));
}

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

std::map<std::string, std::vector<std::string>> skippedFolders(Database &d) {
    std::map<std::string, std::vector<std::string>> out;
    for (const auto &system : propsOf(d, "skip_folder"))
        for (const auto &folder : system.second) out[system.first].push_back(folder.first);
    return out;
}

bool setSkippedFolders(Database &d, const std::string &system, const std::vector<std::string> &folders) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return false;
    const auto before = skippedFolders(d);
    const auto found = before.find(system);
    bool ok = true;
    if (found != before.end())
        for (const std::string &folder : found->second) ok = setProp(d, "skip_folder", system, folder, "") && ok;
    for (const std::string &folder : folders) ok = setProp(d, "skip_folder", system, folder, "1") && ok;
    return ok && transaction.commit();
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
std::vector<Identity> identities(Database &d) {
    const std::vector<Root> under = roots(d);
    std::vector<Identity> out;
    Statement s(d, "SELECT f.gfl_rot_id, f.gfl_path, f.gfl_gam_id, h.fhs_value FROM tbl_game_file f "
                   "LEFT JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' WHERE f.gfl_state = 'ok'");
    std::map<std::string, std::vector<std::string>> former;   // game -> the games merged into it
    {
        Statement m(d, "SELECT prp_value, prp_owner FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into'");
        while (m.row()) former[m.textAt(0)].push_back(m.textAt(1));
    }
    while (s.row()) out.push_back({join(under, s.textAt(0), s.textAt(1)), s.textAt(2), s.textAt(3), former[s.textAt(2)]});
    return out;
}

std::vector<FileRow> files(Database &d, const std::string &listKey) {
    std::vector<FileRow> out;
    Statement s(d, "SELECT f.gfl_rot_id, f.gfl_path, h.fhs_value FROM tbl_game g JOIN tbl_game_file f ON f.gfl_gam_id = g.gam_id "
                   "LEFT JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' WHERE g.gam_sys_key = ? AND f.gfl_state = 'ok' ORDER BY f.gfl_sort");
    s.text(listKey);
    while (s.row()) {
        FileRow row;
        row.rootId = numberOf(s.textAt(0));
        row.path = s.textAt(1);
        row.romId = s.textAt(2);
        out.push_back(row);
    }
    return out.empty() ? groupFiles(d, listKey) : out;
}

namespace {

// The files of one system against the new list. A file that is known keeps its game; a new one joins the game with its title key or
// starts one; one that is gone is marked missing, never deleted (its game may carry what the user did).
// What a reconcile needs besides the rows of the database.
struct Context {
    std::vector<Root> roots;   // as stored, by number
    std::function<std::string(const std::string &, const std::string &)> fingerprint;
    std::function<bool(const std::string &)> mounted;
    long moved = 0, missing = 0, offline = 0, undecided = 0, unlisted = 0;   // what changed
};

std::string baseName(const std::string &path) { return path.substr(path.find_last_of('/') + 1); }
std::string stemOf(const std::string &path) {
    const std::string name = baseName(path);
    return name.substr(0, name.find_last_of('.'));
}

std::string storedHash(Database &d, long long file, const char *algorithm) {
    Statement s(d, "SELECT fhs_value FROM tbl_file_hash WHERE fhs_gfl_id = ? AND fhs_algo = ?");
    s.number(file).text(algorithm);
    const std::string value = s.row() ? s.textAt(0) : std::string();
    return value == "-" ? std::string() : value;
}

// True when the user has done something with the game: it is in a list, has a chosen version, or carries curated values.
bool hasUserData(Database &d, const std::string &game) {
    Statement s(d, "SELECT 1 FROM tbl_list_entry WHERE lse_gam_id = ?1 UNION ALL SELECT 1 FROM tbl_prop WHERE prp_scope = 'game' AND prp_owner = ?1 "
                   "AND prp_name IN ('preferred_file', 'title') UNION ALL SELECT 1 FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into' "
                   "AND prp_value = ?1 UNION ALL SELECT 1 FROM tbl_game_field WHERE gfd_gam_id = ?1 UNION ALL "
                   "SELECT 1 FROM tbl_game_ref WHERE grf_gam_id = ?1 UNION ALL SELECT 1 FROM tbl_game_media WHERE gmd_gam_id = ?1 AND gmd_chosen = 1 LIMIT 1");
    s.text(game);
    return s.row();
}

bool setCandidates(Database &d, long long file, const std::vector<std::pair<std::string, std::string>> &places, const std::string &reason) {
    bool ok = Statement(d, "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?").number(file).run();
    Statement insert(d, "INSERT INTO tbl_game_candidate (gcd_gfl_id, gcd_rot_id, gcd_path, gcd_reason, gcd_found_at) VALUES (?, ?, ?, ?, ?)");
    for (const auto &place : places) ok = insert.number(file).text(place.first).text(place.second).text(reason).number(std::time(nullptr)).run() && ok;
    return ok;
}

// The file is now at (rootId, path): the row moves, the old place goes to the history, and what named the old path names the new one.
bool moveFile(Database &d, const std::vector<Root> &under, long long file, const std::string &rootId, const std::string &path) {
    std::string oldRoot, oldPath, game;
    {
        Statement s(d, "SELECT gfl_rot_id, gfl_path, gfl_gam_id FROM tbl_game_file WHERE gfl_id = ?");
        s.number(file);
        if (!s.row()) return false;
        oldRoot = s.textAt(0);
        oldPath = s.textAt(1);
        game = s.textAt(2);
    }
    bool ok = Statement(d, "INSERT INTO tbl_file_path_history (fph_gfl_id, fph_rot_id, fph_path, fph_until_at) VALUES (?, ?, ?, ?)")
                  .number(file).text(oldRoot).text(oldPath).number(std::time(nullptr)).run();
    ok = Statement(d, "UPDATE tbl_game_file SET gfl_rot_id = ?, gfl_path = ?, gfl_state = 'ok' WHERE gfl_id = ?").text(rootId).text(path).number(file).run() && ok;
    ok = Statement(d, "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?").number(file).run() && ok;
    // A list entry's name follows the file only when it was the file's name.
    ok = Statement(d, "UPDATE tbl_list_entry SET lse_name = CASE WHEN lse_name = ?1 THEN ?2 WHEN lse_name = ?3 THEN ?4 ELSE lse_name END, "
                      "lse_rot_id = ?5, lse_path = ?6, lse_gam_id = ?7 WHERE lse_rot_id = ?8 AND lse_path = ?9")
             .text(stemOf(oldPath)).text(stemOf(path)).text(baseName(oldPath)).text(baseName(path)).text(rootId).text(path).text(game).text(oldRoot).text(oldPath).run() && ok;
    const std::string before = join(under, oldRoot, oldPath), after = join(under, rootId, path);
    if (prop(d, "game", game, "preferred_file") == before) ok = setProp(d, "game", game, "preferred_file", after) && ok;
    return ok;
}

bool removeGame(Database &d, const std::string &game);

struct Lost { long long id; std::string game, rootId, path, state; };
struct Fresh { size_t row; std::string rootId, full; long long size = -1; std::map<std::string, std::string> hashes; bool taken = false; };

// Where a file stands in its list and what its name says about it.
bool storeFacts(Database &d, long long file, long long sort, const std::string &region, const std::string &release, long long revision) {
    return Statement(d, "UPDATE tbl_game_file SET gfl_sort = ?, gfl_region = NULLIF(?, ''), gfl_release = NULLIF(?, ''), gfl_revision = NULLIF(?, 0) "
                        "WHERE gfl_id = ?")
        .number(sort).text(region).text(release).number(revision).number(file).run();
}

// The file (or the disc in its folder) is where it was: a list that leaves it out does not make it lost. A scan leaves out what is
// no game, what lies deeper than it reads, and after "jump start" most of everything.
bool stillThere(const std::string &path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    return S_ISREG(st.st_mode) || (S_ISDIR(st.st_mode) && !romid::of(path, {}).empty());
}

std::string lowered(std::string text) {
    for (char &c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// The row of a copy that another file replaced leaves its place: what named it names `keep` (another file with its ROM), or, without
// one, stays on the place and so follows the file that comes back there. Its game goes too when nothing of it is left.
bool dropCopy(Database &d, const std::vector<Root> &under, long long file, const std::string &keepRoot, const std::string &keepPath) {
    std::string rootId, path, game;
    {
        Statement s(d, "SELECT gfl_rot_id, gfl_path, gfl_gam_id FROM tbl_game_file WHERE gfl_id = ?");
        s.number(file);
        if (!s.row()) return false;
        rootId = s.textAt(0);
        path = s.textAt(1);
        game = s.textAt(2);
    }
    bool ok = true;
    if (!keepPath.empty())
        ok = Statement(d, "UPDATE tbl_list_entry SET lse_rot_id = ?1, lse_path = ?2, lse_gam_id = (SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ?1 "
                          "AND gfl_path = ?2 LIMIT 1) WHERE lse_rot_id = ?3 AND lse_path = ?4 AND NOT EXISTS (SELECT 1 FROM tbl_list_entry o WHERE "
                          "o.lse_lst_id = tbl_list_entry.lse_lst_id AND o.lse_rot_id = ?1 AND o.lse_path = ?2)")
                 .text(keepRoot).text(keepPath).text(rootId).text(path).run() && ok;
    if (prop(d, "game", game, "preferred_file") == join(under, rootId, path))
        ok = setProp(d, "game", game, "preferred_file", keepPath.empty() ? std::string() : join(under, keepRoot, keepPath)) && ok;
    for (const char *sql : {"DELETE FROM tbl_file_hash WHERE fhs_gfl_id = ?", "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?",
                            "DELETE FROM tbl_file_path_history WHERE fph_gfl_id = ?", "DELETE FROM tbl_game_file WHERE gfl_id = ?"})
        ok = Statement(d, sql).number(file).run() && ok;
    return ok;
}

// Which of the files that are new in this list are files that are gone (docs/CURATION.md, 3.2 and 3.9). Exactly one certain
// candidate moves the file; several leave it "ambiguous", a likely one "proposal", none "missing". Returns false on a write error.
bool reconcile(Database &d, Context &context, const std::vector<Lost> &lost, std::vector<Fresh> &fresh, const std::vector<FileRow> &rows) {
    auto hashOf = [&](Fresh &f, const char *algorithm) -> const std::string & {
        auto it = f.hashes.find(algorithm);
        if (it == f.hashes.end()) it = f.hashes.emplace(algorithm, context.fingerprint ? context.fingerprint(algorithm, f.full) : std::string()).first;
        return it->second;
    };
    std::map<std::string, std::vector<size_t>> byName;
    for (size_t i = 0; i < fresh.size(); ++i) byName[baseName(rows[fresh[i].row].path)].push_back(i);

    struct Match { std::vector<size_t> sure, likely; };
    std::vector<Match> matches(lost.size());
    std::map<size_t, int> claims;   // how many gone files are sure of a new one
    for (size_t i = 0; i < lost.size(); ++i) {
        const Lost &gone = lost[i];
        const std::string arc = storedHash(d, gone.id, "arc1"), fp = storedHash(d, gone.id, "fp1"), crc = storedHash(d, gone.id, "crc32");
        const long long size = fp.empty() ? -1 : std::atoll(fp.c_str());
        const bool user = !fp.empty() && hasUserData(d, gone.game);
        Match &m = matches[i];
        const std::string rom = storedHash(d, gone.id, "rom");
        if (!rom.empty())
            for (size_t j = 0; j < fresh.size(); ++j)
                if (rows[fresh[j].row].romId == rom) m.sure.push_back(j);
        if (m.sure.empty() && !arc.empty())
            for (size_t j = 0; j < fresh.size(); ++j)
                if (hashOf(fresh[j], "arc1") == arc) m.sure.push_back(j);
        if (m.sure.empty() && !fp.empty())
            for (size_t j = 0; j < fresh.size(); ++j) {
                Fresh &f = fresh[j];
                if (f.size == -1) { struct stat st; f.size = stat(f.full.c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : -2; }
                if (f.size != size || hashOf(f, "fp1") != fp) continue;
                // Up to 256 KiB "fp1" has read the whole file (fingerprint::of).
                if (!user || size <= 256 * 1024 || (!crc.empty() && hashOf(f, "crc32") == crc)) m.sure.push_back(j);
                else m.likely.push_back(j);
            }
        const auto named = byName.find(baseName(gone.path));
        // Several alike: the one that kept its name.
        if (m.sure.size() > 1 && named != byName.end()) {
            std::vector<size_t> same;
            for (size_t j : m.sure)
                if (std::find(named->second.begin(), named->second.end(), j) != named->second.end()) same.push_back(j);
            if (same.size() == 1) m.sure = same;
        }
        if (m.sure.empty() && m.likely.empty() && fp.empty() && rom.empty() && named != byName.end()) m.likely = named->second;
        // Copies of one ROM: there is nothing to ask, the game takes the first.
        if (m.sure.size() > 1 && romid::exact(rom) &&
            std::all_of(m.sure.begin(), m.sure.end(), [&](size_t j) { return rows[fresh[j].row].romId == rom; }))
            m.sure.resize(1);
        for (size_t j : m.sure) ++claims[j];
    }

    bool ok = true;
    // A card that does not tell capitals apart says the old name is there when only they changed.
    std::set<std::string> arriving;
    for (const Fresh &f : fresh) arriving.insert(lowered(f.full));
    for (size_t i = 0; i < lost.size(); ++i) {
        const Lost &gone = lost[i];
        const Match &m = matches[i];
        // Several gone files can be sure of one new one when they were copies of a ROM: the first takes it, the others are gone.
        const std::string rom = storedHash(d, gone.id, "rom");
        const bool sameRom = romid::exact(rom) && m.sure.size() == 1 && rows[fresh[m.sure[0]].row].romId == rom;
        if (m.sure.size() == 1 && !fresh[m.sure[0]].taken && (claims[m.sure[0]] == 1 || sameRom)) {
            Fresh &f = fresh[m.sure[0]];
            const FileRow &row = rows[f.row];
            f.taken = true;
            ok = moveFile(d, context.roots, gone.id, f.rootId, row.path) && ok;
            ++context.moved;
            ok = storeFacts(d, gone.id, (long long)f.row, row.region, row.release, row.revision) && ok;
            continue;
        }
        const std::string full = join(context.roots, gone.rootId, gone.path);
        if (!arriving.count(lowered(full)) && stillThere(full)) {
            if (gone.state == "unlisted") continue;
            ok = setCandidates(d, gone.id, {}, "") && ok;
            ok = Statement(d, "UPDATE tbl_game_file SET gfl_state = 'unlisted' WHERE gfl_id = ?").number(gone.id).run() && ok;
            ++context.unlisted;
            continue;
        }
        const std::vector<size_t> none;
        const std::vector<size_t> &found = sameRom ? none : m.sure.empty() ? m.likely : m.sure;
        std::string state = found.empty() ? "missing" : m.sure.empty() ? "proposal" : "ambiguous";
        if (found.empty()) {
            // Candidates of an earlier scan are no longer new; they stay while they are listed.
            if (gone.state == "proposal" || gone.state == "ambiguous") {
                Statement s(d, "SELECT 1 FROM tbl_game_candidate c JOIN tbl_game_file f ON f.gfl_rot_id = c.gcd_rot_id AND f.gfl_path = c.gcd_path "
                               "WHERE c.gcd_gfl_id = ? LIMIT 1");
                s.number(gone.id);
                if (s.row()) state = gone.state;
            }
            if (state == "missing") ok = setCandidates(d, gone.id, {}, "") && ok;
        } else {
            std::vector<std::pair<std::string, std::string>> places;
            for (size_t j : found) places.push_back({fresh[j].rootId, rows[fresh[j].row].path});
            ok = setCandidates(d, gone.id, places, m.sure.empty() ? "looks alike" : "several alike") && ok;
        }
        if (state != gone.state) ++(state == "missing" ? context.missing : context.undecided);
        if (state != gone.state) ok = Statement(d, "UPDATE tbl_game_file SET gfl_state = ? WHERE gfl_id = ?").text(state).number(gone.id).run() && ok;
    }
    return ok;
}

bool replaceSystemFiles(Database &d, Context &context, const std::string &system, const std::vector<FileRow> &rows) {
    struct Known { long long id; int sort; std::string state; bool wanted; std::string game; };
    std::map<std::pair<std::string, std::string>, Known> known;
    {
        Statement s(d, "SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path, f.gfl_sort, f.gfl_state, g.gam_id FROM tbl_game g JOIN tbl_game_file f "
                       "ON f.gfl_gam_id = g.gam_id WHERE g.gam_sys_key = ?");
        s.text(system);
        while (s.row()) known[{s.textAt(1), s.textAt(2)}] = {s.numberAt(0), int(s.numberAt(3)), s.textAt(4), false, s.textAt(5)};
    }
    // Which game a new file joins is decided by the group the game list puts it in (FileRow::group), not by its title alone.
    // The names a game already has from its files: one per region (a game is called differently from region to region).
    struct Names { std::set<std::string> regions; int next = 0; };
    std::map<std::string, Names> names;                       // by game
    std::vector<std::pair<std::string, std::string>> titled;  // title key of a scanned name, game
    {
        Statement s(d, "SELECT t.gtt_title_key, g.gam_id, t.gtt_source, ifnull(t.gtt_region, ''), t.gtt_seq FROM tbl_game g "
                       "JOIN tbl_game_title t ON t.gtt_gam_id = g.gam_id WHERE g.gam_sys_key = ?");
        s.text(system);
        std::set<std::string> merged;
        {
            Statement m(d, "SELECT prp_owner FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into'");
            while (m.row()) merged.insert(m.textAt(0));
        }
        while (s.row()) {
            if (merged.count(s.textAt(1))) continue;
            Names &n = names[s.textAt(1)];
            n.next = std::max(n.next, int(s.numberAt(4)) + 1);
            if (s.textAt(2) != "scan") continue;
            n.regions.insert(s.textAt(3));
            titled.push_back({s.textAt(0), s.textAt(1)});
        }
    }
    // Games none of whose files was ever read: their id is made of the title, until a scan can read one.
    // CROSS JOIN: the game's files first. Left to itself SQLite starts at the index by algorithm and goes through every ROM id
    // of the library for every game, minutes on the device (Issue #12).
    std::vector<std::string> unread;
    {
        Statement s(d, "SELECT g.gam_id FROM tbl_game g WHERE g.gam_sys_key = ? AND NOT EXISTS (SELECT 1 FROM tbl_game_file f "
                       "CROSS JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' WHERE f.gfl_gam_id = g.gam_id)");
        s.text(system);
        while (s.row()) unread.push_back(s.textAt(0));
    }
    const auto groupOf = [](const FileRow &row) -> const std::string & {
        return !row.group.empty() ? row.group : !row.titleKey.empty() ? row.titleKey : row.path;
    };
    std::map<std::string, std::set<std::string>> groupGames;   // group -> the games its known files belong to
    std::set<std::string> listed;                              // games with a file in this list
    bool ok = true;
    // A file that moved goes by its new name too (a region the game did not name yet, or its only file).
    const auto followName = [&](const std::string &game, const FileRow &row) {
        const std::string title = row.title.empty() ? row.path : row.title, key = row.titleKey.empty() ? row.path : row.titleKey;
        Names &named = names[game];
        bool ok = true;
        if (named.regions.insert(row.region).second) {
            ok = Statement(d, "INSERT INTO tbl_game_title (gtt_gam_id, gtt_seq, gtt_source, gtt_region, gtt_title, gtt_title_key) VALUES (?, ?, 'scan', NULLIF(?, ''), ?, ?)")
                     .text(game).number(named.next++).text(row.region).text(title).text(key).run();
        } else {
            ok = Statement(d, "UPDATE tbl_game_title SET gtt_title = ?1, gtt_title_key = ?2 WHERE gtt_gam_id = ?3 AND gtt_source = 'scan' AND "
                              "ifnull(gtt_region, '') = ?4 AND gtt_title_key IS NOT ?2 AND (SELECT COUNT(*) FROM tbl_game_file WHERE gfl_gam_id = ?3) = 1")
                     .text(title).text(key).text(game).text(row.region).run();
        }
        if (!prop(d, "game", game, "preferred_title").empty()) ok = setProp(d, "game", game, "preferred_title", title) && ok;
        return ok;
    };
    const long long now = std::time(nullptr);
    Statement update(d, "UPDATE tbl_game_file SET gfl_sort = ?, gfl_state = ? WHERE gfl_id = ?");
    Statement work(d, "INSERT OR IGNORE INTO tbl_work (wrk_id, wrk_created_at) VALUES (?, ?)");
    Statement game(d, "INSERT INTO tbl_game (gam_id, gam_sys_key, gam_wrk_id, gam_media_key, gam_created_at) VALUES (?, ?, ?, ?, ?)");
    Statement title(d, "INSERT INTO tbl_game_title (gtt_gam_id, gtt_seq, gtt_source, gtt_region, gtt_title, gtt_title_key) "
                       "VALUES (?, ?, 'scan', NULLIF(?, ''), ?, ?)");
    Statement file(d, "INSERT INTO tbl_game_file (gfl_gam_id, gfl_rot_id, gfl_path, gfl_region, gfl_release, gfl_revision, gfl_sort, gfl_state) "
                      "VALUES (?, ?, ?, NULLIF(?, ''), NULLIF(?, ''), NULLIF(?, 0), ?, 'ok')");
    // A file is back at a place it had before, and a copy that took that place in between is still on record there: the file takes its
    // place again, with what the user did, and the copy's row goes (Issue #12).
    {
        std::map<std::pair<std::string, std::string>, size_t> at;   // place -> row
        for (size_t i = 0; i < rows.size(); ++i) at[{std::to_string(rows[i].rootId), rows[i].path}] = i;
        std::vector<std::pair<std::string, std::string>> gone;
        for (const auto &entry : known) {
            const size_t root = size_t(numberOf(entry.first.first));
            if (at.count(entry.first) || (context.mounted && root < context.roots.size() && !context.mounted(context.roots[root].path))) continue;
            gone.push_back(entry.first);
        }
        for (const auto &from : gone) {
            const Known back = known[from];
            const std::string rom = storedHash(d, back.id, "rom");
            if (rom.empty() || stillThere(join(context.roots, from.first, from.second))) continue;
            std::vector<std::pair<std::string, std::string>> before;
            {
                Statement s(d, "SELECT fph_rot_id, fph_path FROM tbl_file_path_history WHERE fph_gfl_id = ? ORDER BY fph_id DESC");
                s.number(back.id);
                while (s.row()) before.push_back({s.textAt(0), s.textAt(1)});
            }
            for (const auto &place : before) {
                const auto row = at.find(place);
                const auto copy = known.find(place);
                if (row == at.end() || copy == known.end() || rows[row->second].romId != rom) continue;
                // Where the copy's own ROM still is, what named the copy goes there.
                const std::string had = storedHash(d, copy->second.id, "rom");
                std::pair<std::string, std::string> keep;
                if (!had.empty() && had != rom)
                    for (const auto &other : known) {
                        const auto listedAt = at.find(other.first);
                        if (other.first != place && listedAt != at.end() && rows[listedAt->second].romId == had) {
                            keep = other.first;
                            break;
                        }
                    }
                const std::string copyGame = copy->second.game;
                ok = dropCopy(d, context.roots, copy->second.id, keep.first, keep.second) && ok;
                // In one list, the returning file and what was left on the place are now the same entry.
                ok = Statement(d, "DELETE FROM tbl_list_entry WHERE lse_rot_id = ?1 AND lse_path = ?2 AND EXISTS (SELECT 1 FROM tbl_list_entry o WHERE "
                                  "o.lse_lst_id = tbl_list_entry.lse_lst_id AND o.lse_rot_id = ?3 AND o.lse_path = ?4)")
                         .text(place.first).text(place.second).text(from.first).text(from.second).run() && ok;
                ok = moveFile(d, context.roots, back.id, place.first, place.second) && ok;
                ok = Statement(d, "UPDATE tbl_list_entry SET lse_gam_id = ?1 WHERE lse_rot_id = ?2 AND lse_path = ?3")
                         .text(back.game).text(place.first).text(place.second).run() && ok;
                const FileRow &now = rows[row->second];
                ok = followName(back.game, now) && ok;
                ++context.moved;
                known[place] = back;
                known[place].state = "moved";   // the list loop writes 'ok' and its place in the list
                known.erase(from);
                bool left = false;
                {
                    Statement s(d, "SELECT 1 FROM tbl_game_file WHERE gfl_gam_id = ? LIMIT 1");
                    s.text(copyGame);
                    left = s.row();
                }
                if (!left && !hasUserData(d, copyGame)) ok = removeGame(d, copyGame) && ok;
                break;
            }
        }
    }
    // A known place that holds another ROM now, while its own ROM is at a new place: the file was moved there and another one took
    // its name. It moves like any other, with what the user did, and the one in its old place is a new file (Issue #12).
    std::set<size_t> movedIn;                                   // rows such a file went to
    std::set<std::pair<std::string, std::string>> vacated;      // the places it left
    {
        std::multimap<std::string, size_t> arrived;   // ROM id -> rows at places that are new
        for (size_t i = 0; i < rows.size(); ++i)
            if (!rows[i].romId.empty() && !known.count({std::to_string(rows[i].rootId), rows[i].path})) arrived.emplace(rows[i].romId, i);
        for (size_t i = 0; i < rows.size() && !arrived.empty(); ++i) {
            const auto it = known.find({std::to_string(rows[i].rootId), rows[i].path});
            if (it == known.end() || rows[i].romId.empty()) continue;
            const std::string before = storedHash(d, it->second.id, "rom");
            if (before.empty() || before == rows[i].romId) continue;
            const auto range = arrived.equal_range(before);
            if (range.first == range.second) continue;   // replaced where it lies (an update): the entry stays
            auto to = range.first;
            bool named = false;
            for (auto other = range.first; other != range.second && !named; ++other)
                if ((named = baseName(rows[other->second].path) == baseName(rows[i].path))) to = other;
            if (!named && !romid::exact(before) && std::next(range.first) != range.second) continue;
            const FileRow &row = rows[to->second];
            ok = moveFile(d, context.roots, it->second.id, std::to_string(row.rootId), row.path) && ok;
            ok = storeFacts(d, it->second.id, (long long)to->second, row.region, row.release, row.revision) && ok;
            ++context.moved;
            it->second.wanted = true;
            movedIn.insert(to->second);
            vacated.insert(it->first);
            arrived.erase(to);
        }
    }
    std::vector<Fresh> fresh;
    std::map<std::pair<std::string, std::string>, size_t> present;   // a known file -> its row
    for (size_t i = 0; i < rows.size(); ++i) {
        const FileRow &row = rows[i];
        const std::string rootId = std::to_string(row.rootId);
        const auto it = known.find({rootId, row.path});
        if (it == known.end() || vacated.count({rootId, row.path})) {
            Fresh f;
            f.row = i;
            f.rootId = rootId;
            f.full = join(context.roots, rootId, row.path);
            f.taken = movedIn.count(i) > 0;
            fresh.push_back(std::move(f));
            continue;
        }
        it->second.wanted = true;
        present[{rootId, row.path}] = i;
        groupGames[groupOf(row)].insert(it->second.game);
        listed.insert(it->second.game);
        if (it->second.state != "ok") ok = Statement(d, "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?").number(it->second.id).run() && ok;
        if (it->second.sort != int(i) || it->second.state != "ok") ok = update.number((long long)i).text("ok").number(it->second.id).run() && ok;
    }
    std::vector<Lost> lost;
    for (const auto &entry : known) {
        if (entry.second.wanted) continue;
        const size_t root = size_t(numberOf(entry.first.first));
        if (context.mounted && root < context.roots.size() && !context.mounted(context.roots[root].path)) {
            if (entry.second.state != "offline") ++context.offline;
            if (entry.second.state != "offline") ok = update.number(entry.second.sort).text("offline").number(entry.second.id).run() && ok;
            continue;
        }
        lost.push_back({entry.second.id, entry.second.game, entry.first.first, entry.first.second, entry.second.state});
    }
    ok = reconcile(d, context, lost, fresh, rows) && ok;
    // What each file of the list is, kept with the file: a later move is recognized by it, and the same ROM elsewhere is this game.
    Statement rom(d, "INSERT OR REPLACE INTO tbl_file_hash (fhs_gfl_id, fhs_algo, fhs_value) VALUES (?, 'rom', ?)");
    std::map<std::string, std::string> romGames;   // ROM id -> the game that holds it
    for (const auto &entry : known) {
        if (!entry.second.wanted) continue;
        const auto at = present.find(entry.first);
        if (at == present.end() || rows[at->second].romId.empty()) continue;
        const std::string &value = rows[at->second].romId;
        if (storedHash(d, entry.second.id, "rom") != value) ok = rom.number(entry.second.id).text(value).run() && ok;
        if (romid::interchangeable(value, entry.first.second)) romGames.emplace(value, entry.second.game);
    }
    // A moved file keeps its game, and counts for its group like any other.
    std::map<size_t, std::string> movedTo;   // row -> game
    for (const Fresh &f : fresh) {
        if (!f.taken) continue;
        Statement owner(d, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ?");
        owner.text(f.rootId).text(rows[f.row].path);
        if (!owner.row()) continue;
        const std::string game = owner.textAt(0);
        movedTo[f.row] = game;
        if (romid::interchangeable(rows[f.row].romId, rows[f.row].path)) romGames.emplace(rows[f.row].romId, game);
        groupGames[groupOf(rows[f.row])].insert(game);
        listed.insert(game);
    }
    // By its title a new file joins only a game that has no file in this list (gone, or on a drive that is not there), and only when
    // exactly one game has the title.
    std::map<std::string, std::set<std::string>> unlisted;   // title key -> games
    for (const auto &entry : titled)
        if (!listed.count(entry.second)) unlisted[entry.first].insert(entry.second);
    std::map<std::string, std::string> started;              // group -> the game its new files go to
    std::map<std::string, std::string> smallestRom;          // group -> the smallest ROM id of its new files: what a new game is made of
    for (const Fresh &f : fresh) {
        if (f.taken || rows[f.row].romId.empty()) continue;
        std::string &smallest = smallestRom[groupOf(rows[f.row])];
        if (smallest.empty() || rows[f.row].romId < smallest) smallest = rows[f.row].romId;
    }
    for (const Fresh &f : fresh) {
        const size_t i = f.row;
        const FileRow &row = rows[i];
        const std::string &rootId = f.rootId;
        if (f.taken) {
            // The game goes by the file's new name too (a region it did not name yet, or its only file).
            const auto owner = movedTo.find(i);
            if (owner == movedTo.end()) continue;
            const std::string &game = owner->second;
            if (!row.romId.empty()) {
                Statement moved(d, "SELECT gfl_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ?");
                moved.text(rootId).text(row.path);
                if (moved.row()) ok = rom.number(moved.numberAt(0)).text(row.romId).run() && ok;
            }
            ok = followName(game, row) && ok;
            continue;
        }
        const std::string key = row.titleKey.empty() ? row.path : row.titleKey;
        const std::string &group = groupOf(row);
        std::string &id = started[group];
        if (id.empty()) {
            const auto members = groupGames.find(group);
            if (members != groupGames.end()) {
                // Two games in one group: the user told them apart. A new file then joins neither.
                if (members->second.size() == 1) id = *members->second.begin();
            } else {
                const auto gone = unlisted.find(key);
                if (gone != unlisted.end() && gone->second.size() == 1) {
                    id = *gone->second.begin();
                    unlisted.erase(gone);
                }
            }
        }
        if (id.empty()) {   // the same ROM in another place is the same game
            const auto same = romid::interchangeable(row.romId, row.path) ? romGames.find(row.romId) : romGames.end();
            if (same != romGames.end()) id = same->second;
        }
        if (id.empty()) {
            const auto smallest = smallestRom.find(group);
            id = gameIdFor(d, system, smallest != smallestRom.end() ? smallest->second : "title:" + key);
            const std::string workId = id;
            ok = work.text(workId).number(now).run() && ok;
            ok = game.text(id).text(system).text(workId).text(row.mediaKey).number(now).run() && ok;
        }
        Names &named = names[id];
        if (named.regions.insert(row.region).second)
            ok = title.text(id).number(named.next++).text(row.region).text(row.title.empty() ? row.path : row.title).text(key).run() && ok;
        ok = file.text(id).text(rootId).text(row.path).text(row.region).text(row.release).number(row.revision).number((long long)i).run() && ok;
        if (!row.romId.empty()) {
            if (romid::interchangeable(row.romId, row.path)) romGames.emplace(row.romId, id);
            Statement added(d, "SELECT gfl_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ?");
            added.text(rootId).text(row.path);
            if (added.row()) ok = rom.number(added.numberAt(0)).text(row.romId).run() && ok;
        }
    }
    // Read for the first time: the game gets the id its content gives, the one a database built anew would give it.
    for (const std::string &old : unread) {
        std::string smallest;
        {
            Statement s(d, "SELECT ifnull(MIN(h.fhs_value), '') FROM tbl_game_file f CROSS JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' "
                           "WHERE f.gfl_gam_id = ?");
            s.text(old);
            if (s.row()) smallest = s.textAt(0);
        }
        if (!smallest.empty()) ok = renameGame(d, old, gameIdFor(d, system, smallest)) && ok;
    }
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

    Context context;
    context.roots = roots(d);
    context.fingerprint = input.fingerprint;
    context.mounted = input.mounted;

    // A drive mounted at another place: a chosen version is kept as a full path, and follows.
    for (const auto &game : propsOf(d, "game")) {
        const auto chosen = game.second.find("preferred_file");
        if (chosen == game.second.end()) continue;
        const std::pair<std::string, std::string> at = split(oldRoots, chosen->second);
        const std::string moved = at.first.empty() ? chosen->second : join(context.roots, at.first, at.second);
        if (moved != chosen->second) ok = setProp(d, "game", game.first, "preferred_file", moved) && ok;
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
            ok = replaceSystemFiles(d, context, old.first, {}) && ok;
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
            ok = replaceSystemFiles(d, context, entry.first, rows) && ok;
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
    ok = ok && transaction.commit();
    if (ok && context.moved + context.missing + context.offline + context.undecided + context.unlisted)
        DebugLog::info("database: " + std::to_string(context.moved) + " files moved, " + std::to_string(context.missing) + " missing, " +
                       std::to_string(context.offline) + " offline, " + std::to_string(context.undecided) + " to be decided, " +
                       std::to_string(context.unlisted) + " there but no longer listed");
    return ok;
}

// ---- fingerprints

std::vector<HashTask> hashTasks(Database &d, size_t limit) {
    std::vector<HashTask> out;
    const std::vector<Root> under = roots(d);
    // A file with a ROM id has been read for it already and is found again by it: it is not read a second time.
    auto add = [&](const char *sql, const char *algorithm) {
        if (out.size() >= limit) return;
        Statement s(d, sql);
        s.text(algorithm).number((long long)(limit - out.size()));
        while (s.row()) out.push_back({s.numberAt(0), join(under, s.textAt(1), s.textAt(2)), algorithm});
    };
    add("SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path FROM tbl_game_file f WHERE f.gfl_state = 'ok' AND NOT EXISTS (SELECT 1 FROM tbl_file_hash r WHERE r.fhs_gfl_id = f.gfl_id AND r.fhs_algo = 'rom') AND NOT EXISTS "
        "(SELECT 1 FROM tbl_file_hash h WHERE h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = ?1) LIMIT ?2", "fp1");
    add("SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path FROM tbl_game_file f WHERE f.gfl_state = 'ok' AND NOT EXISTS (SELECT 1 FROM tbl_file_hash r WHERE r.fhs_gfl_id = f.gfl_id AND r.fhs_algo = 'rom') AND f.gfl_path LIKE '%.mra' AND NOT EXISTS "
        "(SELECT 1 FROM tbl_file_hash h WHERE h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = ?1) LIMIT ?2", "arc1");
    add("SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path FROM tbl_game_file f WHERE f.gfl_state = 'ok' AND NOT EXISTS (SELECT 1 FROM tbl_file_hash r WHERE r.fhs_gfl_id = f.gfl_id AND r.fhs_algo = 'rom') AND f.gfl_gam_id IN "
        "(SELECT lse_gam_id FROM tbl_list_entry WHERE lse_gam_id IS NOT NULL UNION SELECT prp_owner FROM tbl_prop WHERE prp_scope = 'game' "
        "AND prp_name = 'preferred_file') AND NOT EXISTS (SELECT 1 FROM tbl_file_hash h WHERE h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = ?1) LIMIT ?2", "crc32");
    return out;
}

bool storeHashes(Database &d, const std::vector<std::pair<HashTask, std::string>> &values) {
    Transaction transaction(d);
    if (!transaction.ok()) return false;
    Statement insert(d, "INSERT OR REPLACE INTO tbl_file_hash (fhs_gfl_id, fhs_algo, fhs_value) VALUES (?, ?, ?)");
    Statement size(d, "UPDATE tbl_game_file SET gfl_size_bytes = ? WHERE gfl_id = ?");
    bool ok = true;
    for (const auto &value : values) {
        ok = insert.number(value.first.file).text(value.first.algorithm).text(value.second.empty() ? "-" : value.second).run() && ok;
        if (value.first.algorithm == "fp1" && !value.second.empty()) ok = size.number(std::atoll(value.second.c_str())).number(value.first.file).run() && ok;
    }
    return ok && transaction.commit();
}

void hashProgress(Database &d, long &hashed, long &files) {
    Statement s(d, "SELECT COUNT(*), SUM(EXISTS (SELECT 1 FROM tbl_file_hash h WHERE h.fhs_gfl_id = f.gfl_id AND h.fhs_algo IN ('rom', 'fp1'))) "
                   "FROM tbl_game_file f WHERE f.gfl_state = 'ok'");
    const bool row = s.row();
    files = row ? long(s.numberAt(0)) : 0;
    hashed = row ? long(s.numberAt(1)) : 0;
}

// ---- lost files

std::vector<LostFile> lostFiles(Database &d) {
    std::vector<LostFile> out;
    const std::vector<Root> under = roots(d);
    {
        Statement s(d, "SELECT f.gfl_id, g.gam_id, g.gam_sys_key, f.gfl_rot_id, f.gfl_path, f.gfl_state, "
                       "(SELECT gtt_title FROM tbl_game_title t WHERE t.gtt_gam_id = g.gam_id ORDER BY gtt_seq LIMIT 1) "
                       "FROM tbl_game_file f JOIN tbl_game g ON g.gam_id = f.gfl_gam_id WHERE f.gfl_state NOT IN ('ok', 'unlisted') ORDER BY g.gam_sys_key, f.gfl_path");
        while (s.row()) {
            LostFile lost;
            lost.file = s.numberAt(0);
            lost.game = s.textAt(1);
            lost.system = s.textAt(2);
            lost.path = join(under, s.textAt(3), s.textAt(4));
            lost.state = s.textAt(5);
            lost.title = s.textAt(6);
            out.push_back(std::move(lost));
        }
    }
    for (LostFile &lost : out) {
        lost.userData = hasUserData(d, lost.game);
        Statement s(d, "SELECT gcd_rot_id, gcd_path, gcd_reason FROM tbl_game_candidate WHERE gcd_gfl_id = ? ORDER BY gcd_id");
        s.number(lost.file);
        while (s.row()) lost.candidates.push_back({join(under, s.textAt(0), s.textAt(1)), s.textAt(2)});
    }
    return out;
}

bool locateTargets(Database &d, const std::string &game, const std::string &query, size_t limit, std::vector<Target> &out) {
    std::string system;
    {
        Statement s(d, "SELECT gam_sys_key FROM tbl_game WHERE gam_id = ?");
        s.text(game);
        if (!s.row()) return false;
        system = s.textAt(0);
    }
    const std::vector<Root> under = roots(d);
    std::vector<std::string> games;
    {
        Statement s(d, "SELECT f.gfl_rot_id, f.gfl_path, g.gam_id, (SELECT gtt_title FROM tbl_game_title t WHERE t.gtt_gam_id = g.gam_id ORDER BY gtt_seq LIMIT 1) "
                       "FROM tbl_game g JOIN tbl_game_file f ON f.gfl_gam_id = g.gam_id WHERE g.gam_sys_key = ?1 AND g.gam_id <> ?2 AND f.gfl_state = 'ok' "
                       "AND instr(lower(f.gfl_path), lower(?3)) > 0 ORDER BY g.gam_created_at DESC, f.gfl_path LIMIT ?4");
        s.text(system).text(game).text(query).number((long long)limit);
        while (s.row()) {
            out.push_back({join(under, s.textAt(0), s.textAt(1)), s.textAt(3), false});
            games.push_back(s.textAt(2));
        }
    }
    for (size_t i = 0; i < out.size(); ++i) out[i].userData = hasUserData(d, games[i]);
    return true;
}

namespace {

// The lost file is at its place again: the same ROM, or, where none was ever read, simply a file there.
bool isBack(const std::string &full, const std::string &system, const std::string &rom) {
    if (rom.empty()) return stillThere(full);
    return romid::of(full, SystemCatalog::extensionsFor(system)) == rom;
}

// A game leaves the database with everything that hangs on it, and the empty rows of the games merged into it.
bool removeGame(Database &d, const std::string &game) {
    std::vector<std::string> merged;
    {
        Statement s(d, "SELECT prp_owner FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into' AND prp_value = ?");
        s.text(game);
        while (s.row()) merged.push_back(s.textAt(0));
    }
    bool ok = Statement(d, "DELETE FROM tbl_prop WHERE prp_scope = 'game' AND prp_owner = ?").text(game).run();
    for (const std::string &old : merged) ok = removeGame(d, old) && ok;
    ok = Statement(d, "DELETE FROM tbl_work WHERE wrk_id = (SELECT gam_wrk_id FROM tbl_game WHERE gam_id = ?1) AND NOT EXISTS "
                      "(SELECT 1 FROM tbl_game WHERE gam_wrk_id = wrk_id AND gam_id <> ?1)").text(game).run() && ok;
    for (const char *sql : {"DELETE FROM tbl_game_title WHERE gtt_gam_id = ?", "DELETE FROM tbl_game_field WHERE gfd_gam_id = ?",
                            "DELETE FROM tbl_game_ref WHERE grf_gam_id = ?", "DELETE FROM tbl_game_media WHERE gmd_gam_id = ?",
                            "DELETE FROM tbl_source_part WHERE spt_gam_id = ?", "DELETE FROM tbl_source_field WHERE sfl_gam_id = ?",
                            "DELETE FROM tbl_game_edit WHERE ged_gam_id = ?", "DELETE FROM tbl_game WHERE gam_id = ?"})
        ok = Statement(d, sql).text(game).run() && ok;
    return ok;
}

}  // namespace

long recoverFiles(Database &d) {
    struct Back { long long file, sort; std::string system; };
    const std::vector<Root> under = roots(d);
    std::vector<Back> back;
    {
        Statement s(d, "SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path, f.gfl_sort, g.gam_sys_key, ifnull(h.fhs_value, '') FROM tbl_game_file f "
                       "JOIN tbl_game g ON g.gam_id = f.gfl_gam_id LEFT JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' "
                       "WHERE f.gfl_state NOT IN ('ok', 'unlisted') AND NOT EXISTS (SELECT 1 FROM tbl_game_file o WHERE o.gfl_rot_id = f.gfl_rot_id "
                       "AND o.gfl_path = f.gfl_path AND o.gfl_state = 'ok')");
        while (s.row())
            if (isBack(join(under, s.textAt(1), s.textAt(2)), s.textAt(4), s.textAt(5))) back.push_back({s.numberAt(0), s.numberAt(3), s.textAt(4)});
    }
    if (back.empty()) return 0;
    Transaction transaction(d);
    if (!transaction.ok()) return 0;
    bool ok = true;
    for (const Back &b : back) {
        // Its place in the list again: the scan that lost it closed the gap.
        ok = Statement(d, "UPDATE tbl_game_file SET gfl_sort = gfl_sort + 1 WHERE gfl_state = 'ok' AND gfl_sort >= ?1 AND gfl_gam_id IN "
                          "(SELECT gam_id FROM tbl_game WHERE gam_sys_key = ?2)").number(b.sort).text(b.system).run() && ok;
        ok = Statement(d, "UPDATE tbl_game_file SET gfl_state = 'ok' WHERE gfl_id = ?").number(b.file).run() && ok;
        ok = Statement(d, "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?").number(b.file).run() && ok;
        ok = setProp(d, "system", b.system, "count", std::to_string(numberOf(prop(d, "system", b.system, "count")) + 1)) && ok;
        // A system whose list had become empty left the menus.
        if (prop(d, "system", b.system, "sort").empty()) ok = setProp(d, "system", b.system, "sort", "9999") && ok;
    }
    if (!ok || !transaction.commit()) return 0;
    DebugLog::info("database: " + std::to_string(back.size()) + " lost files are back");
    return long(back.size());
}

Forget forget(Database &d, const std::string &game, long long file, bool dryRun, Forgotten &out) {
    out = Forgotten();
    Transaction transaction(d, true);
    if (!transaction.ok()) return Forget::Failed;
    const std::vector<Root> under = roots(d);
    std::string system, state, rootId, path, rom;
    {
        Statement s(d, "SELECT g.gam_sys_key, f.gfl_state, f.gfl_rot_id, f.gfl_path, ifnull(h.fhs_value, '') FROM tbl_game_file f "
                       "JOIN tbl_game g ON g.gam_id = f.gfl_gam_id LEFT JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' "
                       "WHERE f.gfl_id = ? AND g.gam_id = ?");
        s.number(file).text(game);
        if (!s.row()) return Forget::NoSuchFile;
        system = s.textAt(0);
        state = s.textAt(1);
        rootId = s.textAt(2);
        path = s.textAt(3);
        rom = s.textAt(4);
    }
    const std::string full = join(under, rootId, path);
    if (state == "ok" || state == "unlisted" || isBack(full, system, rom)) return Forget::NotLost;
    std::string keptRoot, keptPath;   // another file of the game: it takes over what named this one
    {
        Statement s(d, "SELECT gfl_rot_id, gfl_path FROM tbl_game_file WHERE gfl_gam_id = ? AND gfl_id <> ? ORDER BY gfl_state <> 'ok', gfl_sort, gfl_id LIMIT 1");
        s.text(game).number(file);
        if (s.row()) {
            keptRoot = s.textAt(0);
            keptPath = s.textAt(1);
        }
    }
    out.gameRemoved = keptPath.empty();
    out.userData = hasUserData(d, game);
    const auto entries = [&] {
        Statement s(d, "SELECT COUNT(*) FROM tbl_list_entry");
        return s.row() ? long(s.numberAt(0)) : 0;
    };
    const long before = entries();
    bool ok = true;
    if (!out.gameRemoved)
        ok = Statement(d, "UPDATE tbl_list_entry SET lse_rot_id = ?1, lse_path = ?2 WHERE lse_rot_id = ?3 AND lse_path = ?4 AND NOT EXISTS "
                          "(SELECT 1 FROM tbl_list_entry o WHERE o.lse_lst_id = tbl_list_entry.lse_lst_id AND o.lse_rot_id = ?1 AND o.lse_path = ?2)")
                 .text(keptRoot).text(keptPath).text(rootId).text(path).run() && ok;
    ok = Statement(d, "DELETE FROM tbl_list_entry WHERE (lse_rot_id = ?1 AND lse_path = ?2) OR lse_gam_id = ?3")
             .text(rootId).text(path).text(out.gameRemoved ? game : std::string()).run() && ok;
    out.listEntries = before - entries();
    if (prop(d, "game", game, "preferred_file") == full) ok = setProp(d, "game", game, "preferred_file", "") && ok;
    for (const char *sql : {"DELETE FROM tbl_file_hash WHERE fhs_gfl_id = ?", "DELETE FROM tbl_game_candidate WHERE gcd_gfl_id = ?",
                            "DELETE FROM tbl_file_path_history WHERE fph_gfl_id = ?", "DELETE FROM tbl_game_file WHERE gfl_id = ?"})
        ok = Statement(d, sql).number(file).run() && ok;
    if (out.gameRemoved) ok = removeGame(d, game) && ok;
    if (!ok) return Forget::Failed;
    if (dryRun) return Forget::Done;   // the transaction is not committed: nothing changes
    return transaction.commit() ? Forget::Done : Forget::Failed;
}

Locate locate(Database &d, const std::string &game, long long file, const std::string &path, bool dryRun) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return Locate::NoSuchFile;
    const std::vector<Root> under = roots(d);
    std::string system, state;
    {
        Statement s(d, "SELECT g.gam_sys_key, f.gfl_state FROM tbl_game_file f JOIN tbl_game g ON g.gam_id = f.gfl_gam_id WHERE f.gfl_id = ? AND g.gam_id = ?");
        s.number(file).text(game);
        if (!s.row()) return Locate::NoSuchFile;
        system = s.textAt(0);
        state = s.textAt(1);
    }
    if (state == "ok") return Locate::NotLost;
    const std::pair<std::string, std::string> at = split(under, path);
    long long target = 0;
    std::string other, otherSystem, region, release;
    long long sort = 0, revision = 0;
    {
        Statement s(d, "SELECT f.gfl_id, g.gam_id, g.gam_sys_key, f.gfl_sort, ifnull(f.gfl_region, ''), ifnull(f.gfl_release, ''), "
                       "ifnull(f.gfl_revision, 0) FROM tbl_game_file f JOIN tbl_game g ON g.gam_id = f.gfl_gam_id "
                       "WHERE f.gfl_rot_id = ? AND f.gfl_path = ? AND f.gfl_state = 'ok'");
        s.text(at.first).text(at.second);
        if (at.first.empty() || !s.row()) return Locate::NoSuchTarget;
        target = s.numberAt(0);
        other = s.textAt(1);
        otherSystem = s.textAt(2);
        sort = s.numberAt(3);
        region = s.textAt(4);
        release = s.textAt(5);
        revision = s.numberAt(6);
    }
    if (otherSystem != system) return Locate::OtherSystem;
    if (other != game && hasUserData(d, other)) return Locate::TargetHasUserData;
    if (dryRun) return Locate::Done;
    // The row the scan made for the target goes; its hashes are the file's, and the lost row takes them over.
    bool ok = Statement(d, "DELETE FROM tbl_game_file WHERE gfl_id = ?").number(target).run();
    ok = Statement(d, "DELETE FROM tbl_file_hash WHERE fhs_gfl_id = ?").number(file).run() && ok;
    ok = Statement(d, "UPDATE tbl_file_hash SET fhs_gfl_id = ? WHERE fhs_gfl_id = ?").number(file).number(target).run() && ok;
    ok = moveFile(d, under, file, at.first, at.second) && ok;
    ok = storeFacts(d, file, sort, region, release, revision) && ok;
    bool empty;
    {
        Statement s(d, "SELECT 1 FROM tbl_game_file WHERE gfl_gam_id = ? LIMIT 1");
        s.text(other);
        empty = !s.row();
    }
    if (other != game && empty) {
        ok = Statement(d, "DELETE FROM tbl_game_title WHERE gtt_gam_id = ?").text(other).run() && ok;
        ok = Statement(d, "DELETE FROM tbl_work WHERE wrk_id = (SELECT gam_wrk_id FROM tbl_game WHERE gam_id = ?1) AND NOT EXISTS "
                          "(SELECT 1 FROM tbl_game WHERE gam_wrk_id = wrk_id AND gam_id <> ?1)").text(other).run() && ok;
        ok = Statement(d, "DELETE FROM tbl_game WHERE gam_id = ?").text(other).run() && ok;
    }
    return ok && transaction.commit() ? Locate::Done : Locate::NoSuchFile;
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
    Transaction transaction(d, true);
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
    Transaction transaction(d, true);
    if (!transaction.ok()) return false;
    bool ok = Statement(d, "DELETE FROM tbl_list_entry WHERE lse_lst_id = ?").text(listId).run();
    ok = setProp(d, "list", listId, "icon", "") && ok;
    ok = Statement(d, "DELETE FROM tbl_list WHERE lst_id = ?").text(listId).run() && ok;
    return ok && transaction.commit();
}

// A version choice is the preferred file of a game (with the names the choice was made under). A file no game list knows is kept under
// the system and title, scope "version".
std::map<std::string, std::vector<SourceRow>> sourceOrders(Database &d) {
    std::map<std::string, std::vector<SourceRow>> out;
    Statement s(d, "SELECT spr_kind, spr_source, spr_enabled FROM tbl_source_priority ORDER BY spr_kind, spr_priority");
    while (s.row()) out[s.textAt(0)].push_back({s.textAt(1), s.numberAt(2) != 0});
    return out;
}

bool writeSourceOrder(Database &d, const std::string &kind, const std::vector<SourceRow> &rows) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return false;
    Statement drop(d, "DELETE FROM tbl_source_priority WHERE spr_kind = ?");
    if (!drop.text(kind).run()) return false;
    Statement add(d, "INSERT INTO tbl_source_priority (spr_kind, spr_source, spr_priority, spr_enabled) VALUES (?, ?, ?, ?)");
    long long priority = 0;
    for (const SourceRow &row : rows)
        if (!add.text(kind).text(row.source).number(++priority).number(row.on ? 1 : 0).run()) return false;
    return transaction.commit();
}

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
    Transaction transaction(d, true);
    if (!transaction.ok()) return false;
    const std::string id = gameOfPath(d, roots(d), row.path);
    bool ok = true;
    for (auto &game : propsOf(d, "game"))   // two games can carry one title (a split): a choice for one of them leaves the other's
        if (id.empty() && game.second["preferred_system"] == row.system && game.second["preferred_title"] == row.title)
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
    Transaction transaction(d, true);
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
    Transaction transaction(d, true);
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
