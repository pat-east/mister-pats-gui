// What the user changed about the games: names, merged and split entries, their log and undo (docs/CURATION.md, "Rename, merge, split").
// Every write is one durable transaction; a dry run goes the same way and is rolled back, so it says exactly what would happen.

#include "Database.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <set>

#include "../GameNames.h"
#include "../RomId.h"
#include "Statement.h"

std::string gameScreenshotKey(const std::string &system, const std::string &title);   // GameNames.cpp

namespace db {
namespace {

constexpr const char *kSeq = "curation.seq";
constexpr size_t kMaxName = 120;   // characters
constexpr char kSep = '\x1f';

std::string one(Database &d, const char *sql, const std::string &value) {
    Statement s(d, sql);
    s.text(value);
    return s.row() ? s.textAt(0) : std::string();
}

bool exists(Database &d, const std::string &game) { return !one(d, "SELECT gam_id FROM tbl_game WHERE gam_id = ?", game).empty(); }
std::string systemOf(Database &d, const std::string &game) { return one(d, "SELECT gam_sys_key FROM tbl_game WHERE gam_id = ?", game); }
std::string mergedInto(Database &d, const std::string &game) { return prop(d, "game", game, "merged_into"); }
bool live(Database &d, const std::string &game) { return exists(d, game) && mergedInto(d, game).empty(); }

std::string ownName(Database &d, const std::string &game) {
    return one(d, "SELECT gfd_value FROM tbl_game_field WHERE gfd_gam_id = ? AND gfd_field = 'name'", game);
}

// The title without a name of the user's: what a merge or split fixed, else the first one a scan found.
std::string titleOf(Database &d, const std::string &game) {
    const std::string fixed = prop(d, "game", game, "title");
    return !fixed.empty() ? fixed : one(d, "SELECT gtt_title FROM tbl_game_title WHERE gtt_gam_id = ? AND gtt_source = 'scan' ORDER BY gtt_seq LIMIT 1", game);
}

std::string shownTitle(Database &d, const std::string &game) {
    const std::string name = ownName(d, game);
    return name.empty() ? titleOf(d, game) : name;
}

std::string mediaOf(Database &d, const std::string &game) {
    const std::string media = prop(d, "game", game, "media_name");
    return media.empty() ? titleOf(d, game) : media;
}

long long revOf(Database &d, const std::string &game) { return std::atoll(prop(d, "game", game, "rev").c_str()); }
bool bumpRev(Database &d, const std::string &game) { return setProp(d, "game", game, "rev", std::to_string(revOf(d, game) + 1)); }

// The name as it is stored, or false: 1 to 120 characters on one line.
bool cleanName(const std::string &in, std::string &out) {
    const size_t a = in.find_first_not_of(' '), b = in.find_last_not_of(' ');
    out = a == std::string::npos ? std::string() : in.substr(a, b - a + 1);
    size_t characters = 0;
    for (unsigned char c : out) {
        if (c < 0x20 || c == 0x7f) return false;
        if ((c & 0xc0) != 0x80) ++characters;
    }
    return !out.empty() && characters <= kMaxName;
}

// ---- the log

struct Log {
    Database &d;
    std::string batch, actor;
    bool ok = true;

    Log(Database &database, const std::string &who) : d(database), actor(who) {
        batch = std::to_string(std::atoll(meta(d, kSeq).c_str()) + 1);
        ok = setMeta(d, kSeq, batch);
    }
    void add(const std::string &game, const std::string &field, const std::string &before, const std::string &after) {
        ok = Statement(d, "INSERT INTO tbl_game_edit (ged_gam_id, ged_field, ged_old_value, ged_new_value, ged_actor, ged_batch_id, ged_changed_at) "
                          "VALUES (?, ?, ?, ?, ?, ?, ?)")
                 .text(game).text(field).text(before).text(after).text(actor).text(batch).number(std::time(nullptr)).run() && ok;
    }
    // A property of a game, changed and noted. An empty value removes it.
    void set(const std::string &game, const std::string &name, const std::string &value) {
        const std::string before = prop(d, "game", game, name);
        if (before == value) return;
        ok = setProp(d, "game", game, name, value) && ok;
        add(game, "prop:" + name, before, value);
    }
};

bool writeName(Database &d, const std::string &game, const std::string &name) {
    if (name.empty()) return Statement(d, "DELETE FROM tbl_game_field WHERE gfd_gam_id = ? AND gfd_field = 'name'").text(game).run();
    return Statement(d, "INSERT OR REPLACE INTO tbl_game_field (gfd_gam_id, gfd_field, gfd_value) VALUES (?, 'name', ?)").text(game).text(name).run();
}

std::string refOf(Database &d, const std::string &game, const std::string &source) {
    Statement s(d, "SELECT grf_ref FROM tbl_game_ref WHERE grf_gam_id = ? AND grf_source = ?");
    s.text(game).text(source);
    return s.row() ? s.textAt(0) : std::string();
}

bool writeRef(Database &d, const std::string &game, const std::string &source, const std::string &ref) {
    if (ref.empty()) return Statement(d, "DELETE FROM tbl_game_ref WHERE grf_gam_id = ? AND grf_source = ?").text(game).text(source).run();
    return Statement(d, "INSERT OR REPLACE INTO tbl_game_ref (grf_gam_id, grf_source, grf_ref) VALUES (?, ?, ?)").text(game).text(source).text(ref).run();
}

struct StoredFile { long long id; std::string rootId, path, game; };

bool storedFile(Database &d, long long id, StoredFile &out) {
    Statement s(d, "SELECT gfl_rot_id, gfl_path, gfl_gam_id FROM tbl_game_file WHERE gfl_id = ?");
    s.number(id);
    if (!s.row()) return false;
    out = {id, s.textAt(0), s.textAt(1), s.textAt(2)};
    return true;
}

// The file belongs to another game now; the list entries that name it say so too.
bool giveFile(Database &d, long long id, const std::string &game) {
    StoredFile file;
    if (!storedFile(d, id, file)) return true;
    return Statement(d, "UPDATE tbl_game_file SET gfl_gam_id = ? WHERE gfl_id = ?").text(game).number(id).run() &&
           Statement(d, "UPDATE tbl_list_entry SET lse_gam_id = ? WHERE lse_rot_id = ? AND lse_path = ?").text(game).text(file.rootId).text(file.path).run();
}

// The names kept in the lists of the files' entries follow the title.
void renameListEntries(Database &d, Log &log, const std::string &game, const std::vector<long long> &files, const std::string &title) {
    for (long long id : files) {
        StoredFile file;
        if (!storedFile(d, id, file)) continue;
        std::vector<std::pair<long long, std::string>> entries;
        {
            Statement s(d, "SELECT lse_id, lse_name FROM tbl_list_entry WHERE lse_rot_id = ? AND lse_path = ?");
            s.text(file.rootId).text(file.path);
            while (s.row()) entries.push_back({s.numberAt(0), s.textAt(1)});
        }
        for (const auto &entry : entries) {
            if (entry.second == title) continue;
            log.ok = Statement(d, "UPDATE tbl_list_entry SET lse_name = ? WHERE lse_id = ?").text(title).number(entry.first).run() && log.ok;
            log.add(game, "listname:" + std::to_string(entry.first), entry.second, title);
        }
    }
}

std::vector<long long> fileIds(const CuratedGame &game) {
    std::vector<long long> out;
    for (const GameFile &file : game.files) out.push_back(file.file);
    return out;
}

// The order in which a version is offered (region, then a release before a beta, then the higher revision; docs/CURATION.md, 12.4).
int regionRank(const std::string &regions, const std::string &order) {
    std::vector<std::string> wanted;
    for (size_t at = 0, end; at < order.size(); at = end + 1) {
        end = order.find(',', at);
        if (end == std::string::npos) end = order.size();
        wanted.push_back(order.substr(at, end - at));
    }
    if (regions.empty()) return 2;
    int best = 5;
    for (size_t at = 0, end; at < regions.size(); at = end + 1) {
        end = regions.find(',', at);
        if (end == std::string::npos) end = regions.size();
        std::string region = regions.substr(at, end - at);
        for (const char *pal : {"de", "fr", "es", "it", "uk", "au", "nl", "se"})
            if (region == pal) region = "eu";
        int rank = region == "wor" ? 1 : 5;
        for (size_t i = 0; i < wanted.size() && i < 3; ++i)
            if (region == wanted[i]) rank = i == 0 ? 0 : int(i) + 2;
        best = std::min(best, rank);
    }
    return best;
}

const GameFile *firstOffered(const std::vector<GameFile> &files, const std::string &regionOrder) {
    const GameFile *best = nullptr;
    auto before = [&](const GameFile &a, const GameFile &b) {
        const bool here = a.state == "ok", there = b.state == "ok";
        if (here != there) return here;
        const int ra = regionRank(a.region, regionOrder), rb = regionRank(b.region, regionOrder);
        if (ra != rb) return ra < rb;
        if (a.release.empty() != b.release.empty()) return a.release.empty();
        if (a.revision != b.revision) return a.revision > b.revision;
        return a.path < b.path;
    };
    for (const GameFile &file : files)
        if (!best || before(file, *best)) best = &file;
    return best;
}

// The file's name as the list would say it without any entry: what is stored under it, and the title in it.
std::string fileName(Database &d, const std::string &systemKey, const std::string &path) {
    return gamenames::nameFor(path, prop(d, "system", systemKey, "disc_based") == "1", {});
}

std::string titleInName(const std::string &name) {
    std::vector<std::string> labels;
    const std::string title = gamenames::versionTitle(name, &labels);
    return title.empty() ? name : title;
}

}  // namespace

Listing listing(Database &d, const std::string &systemKey) {
    Listing out;
    {
        Statement s(d, "SELECT f.gfl_rot_id, f.gfl_path, f.gfl_gam_id FROM tbl_game g JOIN tbl_game_file f ON f.gfl_gam_id = g.gam_id "
                       "WHERE g.gam_sys_key = ? AND f.gfl_state = 'ok'");
        s.text(systemKey);
        while (s.row()) {
            out.files.push_back({std::atoi(s.textAt(0).c_str()), s.textAt(1), s.textAt(2)});
            out.games[s.textAt(2)];
        }
    }
    std::map<std::string, std::string> scanned;   // game -> the first title a scan found
    {
        Statement s(d, "SELECT t.gtt_gam_id, t.gtt_title FROM tbl_game g JOIN tbl_game_title t ON t.gtt_gam_id = g.gam_id "
                       "WHERE g.gam_sys_key = ? AND t.gtt_source = 'scan' ORDER BY t.gtt_gam_id, t.gtt_seq");
        s.text(systemKey);
        while (s.row()) scanned.emplace(s.textAt(0), s.textAt(1));
    }
    {
        Statement s(d, "SELECT f.gfd_gam_id, f.gfd_value FROM tbl_game g JOIN tbl_game_field f ON f.gfd_gam_id = g.gam_id "
                       "WHERE g.gam_sys_key = ? AND f.gfd_field = 'name'");
        s.text(systemKey);
        while (s.row()) out.games[s.textAt(0)].name = s.textAt(1);
    }
    std::vector<std::pair<std::string, std::string>> merged;   // added game -> base
    {
        Statement s(d, "SELECT p.prp_owner, p.prp_name, p.prp_value FROM tbl_game g JOIN tbl_prop p ON p.prp_scope = 'game' AND p.prp_owner = g.gam_id "
                       "WHERE g.gam_sys_key = ? AND p.prp_name IN ('title', 'media_name', 'merged_into')");
        s.text(systemKey);
        while (s.row()) {
            const std::string game = s.textAt(0), name = s.textAt(1), value = s.textAt(2);
            if (name == "title") out.games[game].title = value;
            else if (name == "media_name") out.games[game].media = value;
            else merged.push_back({game, value});
        }
    }
    for (auto &game : out.games)
        if (game.second.title.empty()) game.second.title = scanned[game.first];
    for (const auto &one_ : merged) {
        const auto base = out.games.find(one_.second);
        if (base == out.games.end()) continue;
        std::string &former = base->second.former;
        for (const std::string &title : {scanned[one_.first], out.games[one_.first].name})
            if (!title.empty()) former += (former.empty() ? "" : "\n") + title;
    }
    return out;
}

bool curatedGame(Database &d, const std::string &asked, CuratedGame &out) {
    std::string id = asked;
    for (int hop = 0; hop < 16; ++hop) {
        const std::string next = mergedInto(d, id);
        if (next.empty()) break;
        id = next;
    }
    if (!exists(d, id)) return false;
    out = CuratedGame();
    out.id = id;
    out.systemKey = systemOf(d, id);
    out.system = one(d, "SELECT sys_name FROM tbl_system WHERE sys_key = ?", out.systemKey);
    if (out.system.empty()) out.system = out.systemKey;
    out.name = ownName(d, id);
    out.title = out.name.empty() ? titleOf(d, id) : out.name;
    out.rev = revOf(d, id);
    {
        Statement s(d, "SELECT prp_owner FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into' AND prp_value = ? ORDER BY prp_owner");
        s.text(id);
        while (s.row()) out.mergedIds.push_back(s.textAt(0));
    }
    std::vector<std::string> games{id};
    games.insert(games.end(), out.mergedIds.begin(), out.mergedIds.end());
    for (const std::string &game : games) {
        Statement s(d, "SELECT gtt_title, gtt_source, ifnull(gtt_region, '') FROM tbl_game_title WHERE gtt_gam_id = ? ORDER BY gtt_seq");
        s.text(game);
        while (s.row()) out.titles.push_back({s.textAt(0), s.textAt(1), s.textAt(2)});
    }
    for (const std::string &game : games) {   // the game's own reference first
        Statement s(d, "SELECT grf_source, grf_ref FROM tbl_game_ref WHERE grf_gam_id = ? ORDER BY grf_source");
        s.text(game);
        while (s.row()) {
            const std::string source = s.textAt(0);
            if (std::none_of(out.refs.begin(), out.refs.end(), [&](const GameRef &r) { return r.source == source; }))
                out.refs.push_back({source, s.textAt(1)});
        }
    }
    const std::vector<Root> under = roots(d);
    const std::string preferred = prop(d, "game", id, "preferred_file");
    Statement s(d, "SELECT f.gfl_id, f.gfl_rot_id, f.gfl_path, ifnull(h.fhs_value, ''), ifnull(f.gfl_region, ''), ifnull(f.gfl_release, ''), "
                   "ifnull(f.gfl_revision, 0), f.gfl_state FROM tbl_game_file f LEFT JOIN tbl_file_hash h ON h.fhs_gfl_id = f.gfl_id AND h.fhs_algo = 'rom' "
                   "WHERE f.gfl_gam_id = ? ORDER BY f.gfl_sort, f.gfl_id");
    s.text(id);
    while (s.row()) {
        GameFile file;
        file.file = s.numberAt(0);
        file.path = join(under, s.textAt(1), s.textAt(2));
        file.romId = s.textAt(3);
        file.region = s.textAt(4);
        file.release = s.textAt(5);
        file.revision = int(s.numberAt(6));
        file.state = s.textAt(7);
        file.preferred = !preferred.empty() && file.path == preferred;
        out.files.push_back(std::move(file));
    }
    return true;
}

Curate setGameName(Database &d, std::string id, std::string wanted, const Change &change, Outcome &out) {
    std::string name;
    if (!wanted.empty() && !cleanName(wanted, name)) return Curate::BadName;
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    if (!live(d, id)) return Curate::NoSuchGame;
    if (change.rev >= 0 && change.rev != revOf(d, id)) return Curate::Stale;
    out.titleBefore = shownTitle(d, id);
    const std::string before = ownName(d, id);
    if (before == name) return curatedGame(d, id, out.game) ? Curate::Done : Curate::Failed;
    Log log(d, change.actor);
    log.add(id, "op", "", "rename");
    log.ok = writeName(d, id, name) && log.ok;
    log.add(id, "name", before, name);
    CuratedGame now;
    if (!curatedGame(d, id, now)) return Curate::Failed;
    renameListEntries(d, log, id, fileIds(now), shownTitle(d, id));
    // A chosen version is looked up by the title the list shows (VersionChoice).
    if (!prop(d, "game", id, "preferred_file").empty()) log.set(id, "preferred_title", shownTitle(d, id));
    log.ok = bumpRev(d, id) && log.ok;
    if (!log.ok || !curatedGame(d, id, out.game)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = log.batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

Curate setPreferredFile(Database &d, std::string id, long long file, const Change &change, Outcome &out) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    if (!live(d, id)) return Curate::NoSuchGame;
    if (change.rev >= 0 && change.rev != revOf(d, id)) return Curate::Stale;
    CuratedGame now;
    if (!curatedGame(d, id, now)) return Curate::Failed;
    out.titleBefore = now.title;
    std::string path;
    for (const GameFile &f : now.files)
        if (f.file == file) path = f.path;
    if (file != 0 && path.empty()) return Curate::NoSuchFile;
    out.preferred = path;
    if (prop(d, "game", id, "preferred_file") == path) {
        out.game = std::move(now);
        return Curate::Done;
    }
    Log log(d, change.actor);
    log.add(id, "op", "", "preferred");
    log.set(id, "preferred_file", path);
    log.set(id, "preferred_system", path.empty() ? std::string() : now.system);
    log.set(id, "preferred_title", path.empty() ? std::string() : now.title);
    log.ok = setProp(d, "version", now.system, now.title, "") && log.ok;   // a choice made before the file had a game
    log.ok = bumpRev(d, id) && log.ok;
    if (!log.ok || !curatedGame(d, id, out.game)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = log.batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

std::string gameRef(Database &d, const std::string &path, const std::string &source) {
    Lock lock(d.mutex);
    const std::pair<std::string, std::string> at = split(roots(d), path);
    Statement file(d, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ?");
    file.text(at.first).text(at.second);
    if (!file.row()) return std::string();
    const std::string game = file.textAt(0);
    Statement s(d, "SELECT grf_ref FROM tbl_game_ref WHERE grf_source = ?1 AND (grf_gam_id = ?2 OR grf_gam_id IN "
                   "(SELECT prp_owner FROM tbl_prop WHERE prp_scope = 'game' AND prp_name = 'merged_into' AND prp_value = ?2)) ORDER BY grf_gam_id <> ?2 LIMIT 1");
    s.text(source).text(game);
    return s.row() ? s.textAt(0) : std::string();
}

Curate setGameRef(Database &d, std::string id, const std::string &source, const std::string &ref, const Change &change, Outcome &out) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    if (!live(d, id)) return Curate::NoSuchGame;
    if (change.rev >= 0 && change.rev != revOf(d, id)) return Curate::Stale;
    CuratedGame now;
    if (!curatedGame(d, id, now)) return Curate::Failed;
    out.titleBefore = now.title;
    std::string before;
    for (const GameRef &r : now.refs)
        if (r.source == source) before = r.ref;
    if (before == ref) {
        out.game = std::move(now);
        return Curate::Done;
    }
    Log log(d, change.actor);
    log.add(id, "op", "", "reference");
    // Taking it away also takes what a merged game brought along, or that would show again.
    std::vector<std::string> games{id};
    if (ref.empty()) games.insert(games.end(), now.mergedIds.begin(), now.mergedIds.end());
    for (const std::string &game : games) {
        const std::string had = refOf(d, game, source);
        if (had == ref) continue;
        log.ok = writeRef(d, game, source, ref) && log.ok;
        log.add(game, "ref:" + source, had, ref);
    }
    log.ok = bumpRev(d, id) && log.ok;
    if (!log.ok || !curatedGame(d, id, out.game)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = log.batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

Curate mergeGames(Database &d, std::string base, std::string add, const std::string &regionOrder, const Change &change, Outcome &out,
                  long long addRev) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    if (!live(d, base) || !live(d, add)) return Curate::NoSuchGame;
    if (base == add) return Curate::SameGame;
    if (systemOf(d, base) != systemOf(d, add)) return Curate::OtherSystem;
    if ((change.rev >= 0 && change.rev != revOf(d, base)) || (addRev >= 0 && addRev != revOf(d, add))) return Curate::Stale;
    CuratedGame kept, added;
    if (!curatedGame(d, base, kept) || !curatedGame(d, add, added)) return Curate::Failed;
    const std::string title = titleOf(d, base), media = mediaOf(d, base), shown = shownTitle(d, base);
    out.titleBefore = shown;

    Log log(d, change.actor);
    log.add(base, "op", add, "merge");

    // The base keeps its preferred version; without one, a file of its own becomes preferred.
    std::string preferred = prop(d, "game", base, "preferred_file");
    const bool has = std::any_of(kept.files.begin(), kept.files.end(), [&](const GameFile &f) { return f.path == preferred; });
    if (!has) {
        const GameFile *first = firstOffered(kept.files, regionOrder);
        preferred = first ? first->path : std::string();
        if (!preferred.empty()) {
            log.set(base, "preferred_file", preferred);
            log.set(base, "preferred_system", kept.system);
            log.set(base, "preferred_title", shown);
        }
    }
    out.preferred = preferred;
    out.droppedName = ownName(d, add);
    out.droppedPreferred = prop(d, "game", add, "preferred_file");
    for (const char *name : {"preferred_file", "preferred_system", "preferred_title"}) log.set(add, name, "");
    log.set(base, "title", title);
    log.set(base, "media_name", media);

    for (const GameFile &file : added.files) {
        log.ok = giveFile(d, file.file, base) && log.ok;
        log.add(base, "file:" + std::to_string(file.file), add, base);
    }
    for (const std::string &earlier : added.mergedIds) log.set(earlier, "merged_into", base);
    log.set(add, "merged_into", base);

    // A list that held the base game already does not hold it a second time.
    std::set<std::pair<std::string, std::string>> baseFiles, addedFiles;
    for (const auto *side : {&kept, &added})
        for (const GameFile &file : side->files) {
            StoredFile stored;
            if (storedFile(d, file.file, stored)) (side == &kept ? baseFiles : addedFiles).insert({stored.rootId, stored.path});
        }
    struct Listed { long long id; std::string list, rootId, path, system, name; };
    std::vector<Listed> entries;
    {
        Statement s(d, "SELECT lse_id, lse_lst_id, lse_rot_id, lse_path, lse_sys_key, lse_name FROM tbl_list_entry WHERE lse_gam_id = ?");
        s.text(base);
        while (s.row()) entries.push_back({s.numberAt(0), s.textAt(1), s.textAt(2), s.textAt(3), s.textAt(4), s.textAt(5)});
    }
    std::set<std::string> holdBase;
    for (const Listed &e : entries)
        if (baseFiles.count({e.rootId, e.path})) holdBase.insert(e.list);
    for (const Listed &e : entries) {
        if (!holdBase.count(e.list) || !addedFiles.count({e.rootId, e.path})) continue;
        log.ok = Statement(d, "DELETE FROM tbl_list_entry WHERE lse_id = ?").number(e.id).run() && log.ok;
        log.add(base, "list:" + std::to_string(e.id), e.list + kSep + e.rootId + kSep + e.path + kSep + e.system + kSep + e.name, "");
        ++out.listEntriesRemoved;
    }
    CuratedGame together;
    if (!curatedGame(d, base, together)) return Curate::Failed;
    renameListEntries(d, log, base, fileIds(together), shown);
    log.ok = bumpRev(d, base) && bumpRev(d, add) && log.ok;
    if (!log.ok || !curatedGame(d, base, out.game)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = log.batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

Curate splitGame(Database &d, std::string id, const std::vector<long long> &asked, const std::string &wanted, const Change &change, Outcome &out) {
    std::string name;
    if (!wanted.empty() && !cleanName(wanted, name)) return Curate::BadName;
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    if (!live(d, id)) return Curate::NoSuchGame;
    if (change.rev >= 0 && change.rev != revOf(d, id)) return Curate::Stale;
    CuratedGame game;
    if (!curatedGame(d, id, game)) return Curate::Failed;
    std::set<long long> chosen(asked.begin(), asked.end());
    std::set<std::string> roms;   // a ROM that is there twice moves with its copy
    for (long long file : chosen) {
        const auto it = std::find_if(game.files.begin(), game.files.end(), [&](const GameFile &f) { return f.file == file; });
        if (it == game.files.end()) return Curate::NoSuchFile;
        if (romid::interchangeable(it->romId, it->path)) roms.insert(it->romId);
    }
    std::vector<GameFile> moved, stay;
    for (const GameFile &file : game.files)
        (chosen.count(file.file) || (romid::interchangeable(file.romId, file.path) && roms.count(file.romId)) ? moved : stay).push_back(file);
    if (moved.empty()) return Curate::NoSuchFile;
    if (stay.empty()) return Curate::NothingLeft;

    const std::string title = titleOf(d, id), media = mediaOf(d, id);
    out.titleBefore = shownTitle(d, id);
    const std::string stem = fileName(d, game.systemKey, moved.front().path), newTitle = titleInName(stem);
    const std::string newMedia = stem == media ? stem + " (2)" : stem;
    std::string rom;
    for (const GameFile &file : moved)
        if (!file.romId.empty() && (rom.empty() || file.romId < rom)) rom = file.romId;
    const std::string made = gameIdFor(d, game.systemKey, rom.empty() ? "title:" + newTitle : rom);

    Log log(d, change.actor);
    log.add(id, "op", made, "split");
    const long long now = std::time(nullptr);
    log.ok = Statement(d, "INSERT OR IGNORE INTO tbl_work (wrk_id, wrk_created_at) VALUES (?, ?)").text(made).number(now).run() && log.ok;
    log.ok = Statement(d, "INSERT INTO tbl_game (gam_id, gam_sys_key, gam_wrk_id, gam_media_key, gam_created_at) VALUES (?, ?, ?, ?, ?)")
                 .text(made).text(game.systemKey).text(made).text(gameScreenshotKey(game.systemKey, newMedia)).number(now).run() && log.ok;
    log.add(made, "created", "", made);
    std::set<std::string> regions;
    int seq = 0;
    for (const GameFile &file : moved) {
        if (!regions.insert(file.region).second) continue;
        const std::string own = titleInName(fileName(d, game.systemKey, file.path));
        log.ok = Statement(d, "INSERT INTO tbl_game_title (gtt_gam_id, gtt_seq, gtt_source, gtt_region, gtt_title, gtt_title_key) "
                              "VALUES (?, ?, 'scan', NULLIF(?, ''), ?, ?)")
                     .text(made).number(seq++).text(file.region).text(own).text(gamenames::versionKey(own)).run() && log.ok;
    }
    // The chosen version goes where its file goes.
    const std::string preferred = prop(d, "game", id, "preferred_file");
    if (std::any_of(moved.begin(), moved.end(), [&](const GameFile &f) { return f.path == preferred; })) {
        log.set(made, "preferred_file", preferred);
        log.set(made, "preferred_system", game.system);
        log.set(made, "preferred_title", name.empty() ? newTitle : name);
        for (const char *prop_ : {"preferred_file", "preferred_system", "preferred_title"}) log.set(id, prop_, "");
    }
    log.set(id, "title", title);
    log.set(id, "media_name", media);
    log.set(made, "title", newTitle);
    log.set(made, "media_name", newMedia);
    if (!name.empty()) {
        log.ok = writeName(d, made, name) && log.ok;
        log.add(made, "name", "", name);
    }
    std::vector<long long> movedIds;
    for (const GameFile &file : moved) {
        log.ok = giveFile(d, file.file, made) && log.ok;
        log.add(made, "file:" + std::to_string(file.file), id, made);
        movedIds.push_back(file.file);
    }
    renameListEntries(d, log, made, movedIds, shownTitle(d, made));

    // A folder below the system's folder whose files end up in two games: a set of disks may be torn apart.
    const std::vector<Root> under = roots(d);
    const std::string systemFolder = prop(d, "system", game.systemKey, "dir");
    auto folder = [](const std::string &path) { return path.substr(0, path.find_last_of('/')); };
    std::set<std::string> kept;
    for (const GameFile &file : stay) kept.insert(folder(file.path));
    for (const GameFile &file : moved) {
        const std::string in = folder(file.path);
        const bool top = in.size() >= systemFolder.size() && in.compare(in.size() - systemFolder.size(), systemFolder.size(), systemFolder) == 0;
        if (kept.count(in) && !top) { out.warnings.push_back("split_folder"); break; }
    }
    log.ok = bumpRev(d, id) && bumpRev(d, made) && log.ok;
    if (!log.ok || !curatedGame(d, id, out.game) || !curatedGame(d, made, out.other)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = log.batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

std::vector<EditBatch> edits(Database &d, const std::string &game, long offset, long limit, long &total) {
    std::vector<EditBatch> all;
    {
        Statement s(d, "SELECT ged_batch_id, ged_gam_id, ged_old_value, ged_new_value, ged_actor, ged_changed_at FROM tbl_game_edit "
                       "WHERE ged_field = 'op' ORDER BY ged_id DESC");
        while (s.row()) {
            EditBatch e;
            e.batch = s.textAt(0);
            e.game = s.textAt(1);
            e.other = s.textAt(2);
            e.kind = s.textAt(3);
            e.actor = s.textAt(4);
            e.at = s.numberAt(5);
            if (game.empty() || e.game == game || e.other == game) all.push_back(std::move(e));
        }
    }
    total = long(all.size());
    std::vector<EditBatch> page;
    for (long i = offset; i < total && long(page.size()) < limit; ++i) {
        EditBatch e = all[size_t(i)];
        Statement s(d, "SELECT ged_field, ged_old_value, ged_new_value FROM tbl_game_edit WHERE ged_batch_id = ? "
                       "AND (ged_field IN ('name', 'prop:preferred_file', 'undone') OR ged_field LIKE 'ref:%') ORDER BY ged_id DESC");
        s.text(e.batch);
        while (s.row()) {
            if (s.textAt(0) == "undone") e.undone = true;
            else if (e.kind == "rename" || e.kind == "reference" || e.kind == "preferred") {
                e.before = s.textAt(1);
                e.after = s.textAt(2);
            }
        }
        page.push_back(std::move(e));
    }
    return page;
}

Curate undoEdit(Database &d, std::string batch, const Change &change, Outcome &out) {
    Transaction transaction(d, true);
    if (!transaction.ok()) return Curate::Failed;
    out = Outcome();
    struct Row { long long id; std::string game, field, before, after; };
    std::vector<Row> rows;
    {
        Statement s(d, "SELECT ged_id, ged_gam_id, ged_field, ged_old_value, ged_new_value FROM tbl_game_edit WHERE ged_batch_id = ? ORDER BY ged_id DESC");
        s.text(batch);
        while (s.row()) rows.push_back({s.numberAt(0), s.textAt(1), s.textAt(2), s.textAt(3), s.textAt(4)});
    }
    const auto op = std::find_if(rows.begin(), rows.end(), [](const Row &r) { return r.field == "op"; });
    if (op == rows.end()) return Curate::NoSuchEdit;
    if (std::any_of(rows.begin(), rows.end(), [](const Row &r) { return r.field == "undone"; })) return Curate::AlreadyUndone;
    const Row main = *op;
    const std::string game = main.game, other = main.before, kind = main.after;
    {
        // A later change of one of these games, still in force, would be overwritten.
        Statement s(d, "SELECT 1 FROM tbl_game_edit e WHERE e.ged_field = 'op' AND e.ged_id > ?1 AND (e.ged_gam_id IN (?2, ?3) OR e.ged_old_value IN (?2, ?3)) "
                       "AND NOT EXISTS (SELECT 1 FROM tbl_game_edit u WHERE u.ged_batch_id = e.ged_batch_id AND u.ged_field = 'undone')");
        s.number(main.id).text(game).text(other.empty() ? game : other);
        if (s.row()) return Curate::ChangedSince;
    }
    // A version chosen on the MiSTer since is not logged, and stays.
    if (kind == "preferred")
        for (const Row &row : rows)
            if (row.field == "prop:preferred_file" && prop(d, "game", game, "preferred_file") != row.after) return Curate::ChangedSince;
    out.titleBefore = shownTitle(d, game);
    bool ok = true;
    for (const Row &row : rows) {
        if (row.field == "name") {
            ok = writeName(d, row.game, row.before) && ok;
        } else if (row.field.compare(0, 4, "ref:") == 0) {
            ok = writeRef(d, row.game, row.field.substr(4), row.before) && ok;
        } else if (row.field.compare(0, 5, "prop:") == 0) {
            ok = setProp(d, "game", row.game, row.field.substr(5), row.before) && ok;
        } else if (row.field.compare(0, 5, "file:") == 0) {
            StoredFile file;
            const long long id = std::atoll(row.field.c_str() + 5);
            if (storedFile(d, id, file) && file.game == row.after) ok = giveFile(d, id, row.before) && ok;
        } else if (row.field.compare(0, 9, "listname:") == 0) {
            ok = Statement(d, "UPDATE tbl_list_entry SET lse_name = ? WHERE lse_id = ? AND lse_name = ?")
                     .text(row.before).number(std::atoll(row.field.c_str() + 9)).text(row.after).run() && ok;
        } else if (row.field.compare(0, 5, "list:") == 0) {
            std::vector<std::string> parts;
            for (size_t at = 0, end; parts.size() < 5; at = end + 1) {
                end = row.before.find(kSep, at);
                parts.push_back(row.before.substr(at, end == std::string::npos ? std::string::npos : end - at));
                if (end == std::string::npos) break;
            }
            if (parts.size() != 5) continue;
            // At its old place when that is still free, else at the end of the list.
            const long long id = std::atoll(row.field.c_str() + 5);
            bool free = false;
            {
                Statement taken(d, "SELECT 1 FROM tbl_list_entry WHERE lse_id = ?");
                taken.number(id);
                free = !taken.row();
            }
            std::string owner;
            {
                Statement s(d, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_rot_id = ? AND gfl_path = ?");
                s.text(parts[1]).text(parts[2]);
                if (s.row()) owner = s.textAt(0);
            }
            Statement insert(d, free ? "INSERT INTO tbl_list_entry (lse_lst_id, lse_gam_id, lse_sys_key, lse_rot_id, lse_path, lse_name, lse_id) VALUES (?, ?, ?, ?, ?, ?, ?)"
                                     : "INSERT INTO tbl_list_entry (lse_lst_id, lse_gam_id, lse_sys_key, lse_rot_id, lse_path, lse_name) VALUES (?, ?, ?, ?, ?, ?)");
            insert.text(parts[0]).text(owner).text(parts[3]).text(parts[1]).text(parts[2]).text(parts[4]);
            if (free) insert.number(id);
            ok = insert.run() && ok;
        } else if (row.field == "created") {
            // What a scan gave the new game since goes back with the rest.
            std::vector<long long> left;
            {
                Statement s(d, "SELECT gfl_id FROM tbl_game_file WHERE gfl_gam_id = ?");
                s.text(row.game);
                while (s.row()) left.push_back(s.numberAt(0));
            }
            for (long long id : left) ok = giveFile(d, id, game) && ok;
            ok = Statement(d, "UPDATE tbl_list_entry SET lse_gam_id = ? WHERE lse_gam_id = ?").text(game).text(row.game).run() && ok;
            for (const char *sql : {"DELETE FROM tbl_game_title WHERE gtt_gam_id = ?", "DELETE FROM tbl_game_field WHERE gfd_gam_id = ?",
                                    "DELETE FROM tbl_prop WHERE prp_scope = 'game' AND prp_owner = ?", "DELETE FROM tbl_work WHERE wrk_id = ?",
                                    "DELETE FROM tbl_game WHERE gam_id = ?"})
                ok = Statement(d, sql).text(row.game).run() && ok;
        }
    }
    Log log(d, change.actor);   // for its number: the GUI sees that something changed
    ok = Statement(d, "INSERT INTO tbl_game_edit (ged_gam_id, ged_field, ged_old_value, ged_new_value, ged_actor, ged_batch_id, ged_changed_at) "
                      "VALUES (?, 'undone', '', '1', ?, ?, ?)").text(game).text(change.actor).text(batch).number(std::time(nullptr)).run() && ok;
    ok = bumpRev(d, game) && ok;
    if (kind == "merge" && exists(d, other)) ok = bumpRev(d, other) && ok;
    if (!ok || !log.ok || !curatedGame(d, game, out.game)) return Curate::Failed;
    if (kind == "merge" && !curatedGame(d, other, out.other)) return Curate::Failed;
    if (change.dryRun) return Curate::Done;
    out.batch = batch;
    return transaction.commit() ? Curate::Done : Curate::Failed;
}

std::string curationSeq(Database &d) { return meta(d, kSeq); }

}  // namespace db
