#include <algorithm>
#include <thread>
#include <chrono>
#include <map>
#include <iterator>
#include <set>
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

#include "VersionChoice.h"
#include "BaseGameLibrary.h"
#include "DbGameDatabase.h"
#include "DbImport.h"
#include "Version.h"
#include "GameNames.h"
#include "RomId.h"
#include "Fingerprint.h"
#include "HashJob.h"
#include "sqlite3.h"
#include "KeptFile.h"
#include "KioskLock.h"
#include "api/ApiConfig.h"
#include "HiddenSystems.h"
#include "Preferences.h"
#include "ScreenScraperSettings.h"
#include "Storage.h"
#include "DatabaseBackupJob.h"
#include "db/Backup.h"
#include "db/Database.h"
#include "db/Cache.h"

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

// ---- moved files (docs/CURATION.md, 3.9): the reconcile and `locate`, with made-up drives and fingerprints
namespace moves {

std::map<std::string, std::string> prints;   // "algorithm path" -> value
std::set<std::string> unplugged;
std::string first;   // the first drive: a real folder, so that sizes can be read

db::GameList listOf(const std::vector<std::string> &paths) {
    db::GameList list;
    list.roots = {{first, "games/SNES"}, {"/r1", "games/SNES"}};
    db::System s;
    s.key = s.name = "SNES";
    s.rootId = 0;
    s.dir = "games/SNES";
    s.count = long(paths.size());
    list.systems = {s};
    std::vector<db::FileRow> &rows = list.lists["SNES"];
    for (const std::string &path : paths) {
        db::FileRow row;
        row.rootId = path[0] == '1' ? 1 : 0;
        row.path = path.substr(2);
        const std::string name = row.path.substr(row.path.find_last_of('/') + 1);
        row.title = name.substr(0, name.find_last_of('.'));
        row.titleKey = row.title;
        rows.push_back(row);
    }
    list.fingerprint = [](const std::string &algorithm, const std::string &path) {
        const auto it = prints.find(algorithm + " " + path);
        return it == prints.end() ? std::string() : it->second;
    };
    list.mounted = [](const std::string &root) { return !unplugged.count(root); };
    return list;
}

void hashAll(db::Database &d) {
    for (int round = 0; round < 3; ++round) {
        std::vector<std::pair<db::HashTask, std::string>> values;
        for (const db::HashTask &task : db::hashTasks(d, 100)) {
            const auto it = prints.find(task.algorithm + " " + task.path);
            values.push_back({task, it == prints.end() ? std::string() : it->second});
        }
        db::storeHashes(d, values);
    }
}

db::LostFile lost(db::Database &d, const std::string &path) {
    for (const db::LostFile &file : db::lostFiles(d))
        if (file.path == path) return file;
    return db::LostFile();
}

// Saving a list that did not change must not grow with the square of the library: it took minutes on the device (Issue #12).
void unchangedIsQuick(const std::string &dir) {
    db::Database *d = db::open(dir + "/quick.db");
    db::GameList list;
    list.roots = {{dir, "games/SNES"}};
    db::System s;
    s.key = s.name = "SNES";
    s.dir = "games/SNES";
    s.count = 16000;
    list.systems = {s};
    for (int i = 0; i < 16000; ++i) {
        db::FileRow row;
        row.path = "Game " + std::to_string(i) + ".sfc";
        row.title = row.titleKey = row.group = "Game " + std::to_string(i);
        row.romId = "3000-" + std::to_string(i);
        list.lists["SNES"].push_back(row);
    }
    check(d && db::replaceGameList(*d, list), "speed: a large list is stored");
    const auto from = std::chrono::steady_clock::now();
    check(db::replaceGameList(*d, list), "speed: and stored again");
    check(std::chrono::steady_clock::now() - from < std::chrono::seconds(5), "speed: an unchanged list takes seconds at most");
}

void tests(const std::string &dir) {
    unchangedIsQuick(dir);
    db::Database *d = db::open(dir + "/moves.db");
    first = dir + "/r0";
    ::mkdir(first.c_str(), 0755);
    const std::string a = first + "/games/SNES/Alpha.sfc", b = first + "/games/SNES/Beta.sfc", c = "/r1/games/SNES/Gamma.sfc";
    prints = {{"fp1 " + a, "100-a"}, {"crc32 " + a, "aaaa"}, {"fp1 " + b, "200-b"}, {"fp1 " + c, "300-c"}};
    check(db::replaceGameList(*d, listOf({"0 games/SNES/Alpha.sfc", "0 games/SNES/Beta.sfc", "1 games/SNES/Gamma.sfc"})), "moves: the first list is stored");
    db::writeList(*d, {"favorites", "favorites", "", "", {{"SNES", a, "Alpha"}, {"SNES", c, "Gamma"}}});
    db::writeList(*d, {"p1", "playlist", "Mine", "", {{"SNES", a, "Alpha"}}});
    db::setVersionChoice(*d, {"SNES", "Alpha", a});
    hashAll(*d);
    long hashed = 0, files = 0;
    db::hashProgress(*d, hashed, files);
    check(hashed == 3 && files == 3, "moves: every file has its fingerprint");
    check(db::hashTasks(*d, 100).empty(), "moves: and none is asked for twice");

    // Renamed, size and content the same.
    const std::string real = dir + "/r0/New.sfc";
    std::ofstream(real) << std::string(100, 'x');
    prints["fp1 " + real] = "100-a";
    prints["crc32 " + real] = "aaaa";
    db::GameList renamed = listOf({"0 games/SNES/Beta.sfc", "1 games/SNES/Gamma.sfc"});
    db::FileRow row;
    row.rootId = 0;
    row.path = "New.sfc";
    row.title = row.titleKey = "New";
    renamed.lists["SNES"].push_back(row);
    check(db::replaceGameList(*d, renamed), "moves: a renamed file is taken up");
    const std::vector<db::Entry> favorites = db::entries(*d, "favorites"), playlist = db::entries(*d, "p1");
    check(favorites.size() == 2 && favorites[0].path == real && favorites[0].name == "New", "moves: the favorite follows, under the new name");
    check(playlist.size() == 1 && playlist[0].path == real, "moves: the playlist entry follows");
    check(db::writeSourceOrder(*d, "facts", {{"launchbox", true}, {"libretro", false}}) && db::sourceOrders(*d)["facts"].size() == 2 &&
              db::sourceOrders(*d)["facts"][0].source == "launchbox" && !db::sourceOrders(*d)["facts"][1].on,
          "sources: the order of a kind and its switches are kept");
    check(db::writeSourceOrder(*d, "facts", {}) && db::sourceOrders(*d).empty(), "sources: no rows is the default again");
    const std::vector<db::VersionRow> chosen = db::versionChoices(*d);
    check(chosen.size() == 1 && chosen[0].path == real && chosen[0].title == "New", "moves: the chosen version follows");
    check(db::lostFiles(*d).empty(), "moves: nothing is missing");

    // A drive that is not plugged in.
    unplugged = {"/r1"};
    db::GameList without = renamed;
    without.lists["SNES"].erase(without.lists["SNES"].begin() + 1);
    db::replaceGameList(*d, without);
    check(lost(*d, c).state == "offline" && lost(*d, c).userData, "moves: without its drive a file is offline");
    check(db::entries(*d, "favorites").size() == 2, "moves: and its favorite stays");
    unplugged.clear();
    db::replaceGameList(*d, renamed);
    check(db::lostFiles(*d).empty(), "moves: with the drive it is back");

    // Gone, then there again under another name, with nothing known that could tie them: locate.
    db::GameList gone = renamed;
    gone.lists["SNES"].erase(gone.lists["SNES"].begin());   // Beta
    db::replaceGameList(*d, gone);
    check(lost(*d, b).state == "missing", "moves: a file that is gone is missing");
    db::writeList(*d, {"p2", "playlist", "Other", "", {{"SNES", b, "Beta"}}});
    db::GameList other = gone;
    row.path = "Delta.sfc";
    row.title = row.titleKey = "Delta";
    other.lists["SNES"].push_back(row);
    db::replaceGameList(*d, other);
    const db::LostFile beta = lost(*d, b);
    const std::string delta = dir + "/r0/Delta.sfc";
    check(beta.state == "missing", "moves: another file is not taken for it");
    const long before = db::durableCommits(*d);
    check(db::locate(*d, beta.game, beta.file, delta, true) == db::Locate::Done && lost(*d, b).state == "missing", "moves: a dry run of locate changes nothing");
    check(db::locate(*d, beta.game, beta.file, "/nowhere", false) == db::Locate::NoSuchTarget, "moves: locate refuses a path the library does not list");
    check(db::locate(*d, beta.game, beta.file, real, false) == db::Locate::TargetHasUserData, "moves: and a game that has user data of its own");
    check(db::locate(*d, beta.game, beta.file, delta, false) == db::Locate::Done, "moves: locate assigns the file");
    check(db::lostFiles(*d).empty() && db::entries(*d, "p2")[0].path == delta, "moves: the playlist follows the located file");
    check(db::durableCommits(*d) > before, "moves: a user's change is committed durably");
    check(db::files(*d, "SNES").size() == 3, "moves: the list holds each file once");

    // Two alike: nobody gets it.
    const std::string one = dir + "/r0/One.sfc", two = dir + "/r0/Two.sfc";
    std::ofstream(one) << std::string(100, 'x');
    std::ofstream(two) << std::string(100, 'x');
    hashAll(*d);
    prints["fp1 " + one] = prints["fp1 " + two] = "100-a";
    prints["crc32 " + one] = prints["crc32 " + two] = "aaaa";
    db::GameList twice = other;
    for (auto it = twice.lists["SNES"].begin(); it != twice.lists["SNES"].end(); ++it)
        if (it->path == "New.sfc") { twice.lists["SNES"].erase(it); break; }
    for (const char *path : {"One.sfc", "Two.sfc"}) {
        row.path = path;
        row.title = row.titleKey = path;
        twice.lists["SNES"].push_back(row);
    }
    std::remove(real.c_str());   // gone from the card, not only from the list
    db::replaceGameList(*d, twice);
    check(lost(*d, real).state == "ambiguous" && lost(*d, real).candidates.size() == 2, "moves: two copies make it ambiguous");
    db::replaceGameList(*d, twice);
    check(lost(*d, real).state == "ambiguous", "moves: and it stays so at the next scan");
    check(db::entries(*d, "favorites")[0].path == real, "moves: the favorite is not moved on a guess");

    // Left out of the list while the file is still there (no game, deeper than the scan reads, a jump start): not lost.
    std::ofstream(first + "/Kept.nvr") << std::string(64, 'k');
    const std::string kept = first + "/Kept.nvr";
    db::GameList withKept = twice;
    row.path = "Kept.nvr";
    row.title = row.titleKey = "Kept";
    withKept.lists["SNES"].push_back(row);
    db::replaceGameList(*d, withKept);
    const size_t lostBefore = db::lostFiles(*d).size(), listedBefore = db::files(*d, "SNES").size();
    db::replaceGameList(*d, twice);
    check(db::lostFiles(*d).size() == lostBefore && lost(*d, kept).path.empty(), "moves: a file that is still there is not lost");
    check(db::files(*d, "SNES").size() == listedBefore - 1, "moves: and it is not listed");
    db::replaceGameList(*d, withKept);
    check(db::files(*d, "SNES").size() == listedBefore, "moves: listed again, it is back");
    db::replaceGameList(*d, twice);

    // Put back where it was, it is found when the lost games are read: no scan. The same content only, where it is known.
    const std::string back = first + "/Back.sfc";
    std::ofstream(back) << std::string(300, 'b');
    db::GameList withBack = twice;
    row.path = "Back.sfc";
    row.title = row.titleKey = "Back";
    row.romId = romid::of(back, {"sfc"});
    withBack.lists["SNES"].push_back(row);
    db::replaceGameList(*d, withBack);
    db::writeList(*d, {"p4", "playlist", "Back", "", {{"SNES", back, "Back"}}});
    const size_t withIt = db::files(*d, "SNES").size();
    std::remove(back.c_str());
    db::replaceGameList(*d, twice);
    db::LostFile gone4 = lost(*d, back);
    check(gone4.state == "missing" && db::recoverFiles(*d) == 0, "back: a file that is away stays lost");
    std::ofstream(back) << std::string(300, 'z');
    check(db::recoverFiles(*d) == 0 && lost(*d, back).state == "missing", "back: another file under its name is not it");
    std::ofstream(back) << std::string(300, 'b');
    check(db::recoverFiles(*d) == 1 && lost(*d, back).path.empty() && db::files(*d, "SNES").size() == withIt, "back: the file is listed again without a scan");

    // Forget.
    db::Forgotten forgotten;
    check(db::forget(*d, gone4.game, gone4.file, false, forgotten) == db::Forget::NotLost, "forget: a file that is there is kept");
    std::remove(back.c_str());
    db::replaceGameList(*d, twice);
    gone4 = lost(*d, back);
    check(db::forget(*d, gone4.game, gone4.file, true, forgotten) == db::Forget::Done && forgotten.gameRemoved && forgotten.userData &&
          forgotten.listEntries == 1 && !lost(*d, back).path.empty() && db::entries(*d, "p4").size() == 1, "forget: a dry run says what goes and changes nothing");
    check(db::forget(*d, gone4.game, gone4.file, false, forgotten) == db::Forget::Done && lost(*d, back).path.empty() && db::entries(*d, "p4").empty(),
          "forget: the entry and its playlist entry are gone");
    check(db::forget(*d, gone4.game, gone4.file, false, forgotten) == db::Forget::NoSuchFile, "forget: once");
    row.romId.clear();

    // The job that takes the fingerprints.
    std::ofstream(first + "/Job.sfc") << std::string(1000, 'j');
    db::GameList job = twice;
    row.path = "Job.sfc";
    row.title = row.titleKey = "Job";
    job.lists["SNES"].push_back(row);
    db::replaceGameList(*d, job);
    {
        HashJob hashes;
        hashes.update(true, 0.0f, dir + "/moves.db");
        hashes.wait();
    }
    bool left = false;
    for (const db::HashTask &task : db::hashTasks(*d, 100)) left = left || task.path == first + "/Job.sfc";
    check(!left, "the hash job takes the fingerprints of the files that are there");
    check(fingerprint::of("fp1", first + "/Job.sfc").compare(0, 5, "1000-") == 0, "a fingerprint names the size");

    // A file too large for "crc32" is not waited for as if it had been read.
    std::ofstream(first + "/Job.sfc").seekp(70 * 1024 * 1024).put('x');
    db::writeList(*d, {"p3", "playlist", "Big", "", {{"SNES", first + "/Job.sfc", "Job"}}});
    const std::time_t before2 = std::time(nullptr);
    {
        HashJob hashes;
        hashes.update(true, 0.0f, dir + "/moves.db");
        hashes.wait();
    }
    check(std::time(nullptr) - before2 < 5, "the hash job does not wait for a file it does not read");

    // The settings backup: playlists and version choices of the database, and back into an empty one.
    const std::string out = dir + "/backup";
    ::mkdir(out.c_str(), 0755);
    db::setVersionChoice(*d, {"SNES", "Delta", delta});
    check(dbimport::exportLists(*d, out) && exists(out + "/playlists/p2.games.txt") && exists(out + "/version-choice.txt"),
          "the backup holds the playlists and the version choices");
    db::List saved{"0123abcd", "playlist", "Couch", "images", {{"SNES", delta, "Delta"}}};
    db::writeList(*d, saved);
    dbimport::exportLists(*d, out);
    db::Database *empty = db::open(dir + "/restored.db");
    std::ofstream(dir + "/marker") << "playlists/0123abcd.title.txt\nplaylists/0123abcd.games.txt\nversion-choice.txt\n";
    check(dbimport::restored(*empty, dir + "/marker", out) && db::entries(*empty, "0123abcd").size() == 1 &&
          db::versionChoices(*empty).size() == 2 && db::lists(*empty, "playlist").size() == 1,
          "a restore brings them into a new database");

    // A file is renamed and a copy of another ROM takes its name, then both are put back (Issue #12).
    for (bool healed : {false, true}) {   // healed: a database an earlier release left with the file reported lost
        const std::string card = dir + (healed ? "/reuse2" : "/reuse");
        ::mkdir(card.c_str(), 0755);
        db::Database *u = db::open(card + "/pats.db");
        auto listOf = [&](std::vector<std::pair<std::string, std::string>> files) {
            db::GameList list = other;
            list.lists["SNES"].clear();
            for (const auto &file : files) {
                db::FileRow entry = row;
                entry.path = file.first;
                entry.title = entry.titleKey = file.first.substr(0, file.first.find('.'));
                entry.romId = file.second;
                list.lists["SNES"].push_back(entry);
            }
            return list;
        };
        const std::string castle = "100-castle", mega = "100-mega";
        const db::GameList start = listOf({{"Castlevania.sfc", castle}, {"Mega Man.sfc", mega}});
        db::replaceGameList(*u, start);
        const std::string base = start.roots[row.rootId].path + "/";
        const std::string at = base + "Castlevania.sfc", moved = base + "Test.sfc";
        db::writeList(*u, {"favorites", "favorites", "", "", {{"SNES", at, "Castlevania"}}});
        db::setVersionChoice(*u, {"SNES", "Castlevania", at});
        db::replaceGameList(*u, listOf({{"Castlevania.sfc", mega}, {"Mega Man.sfc", mega}, {"Test.sfc", castle}}));
        check(db::entries(*u, "favorites")[0].path == moved, "reused name: the favorite moves with the ROM");
        db::writeList(*u, {"recent", "recent", "", "", {{"SNES", moved, "Test"}, {"SNES", at, "Castlevania"}}});
        if (healed) {   // what the earlier release did: the copy's row takes the ROM, the moved file is gone
            sqlite3 *h = nullptr;
            sqlite3_open((card + "/pats.db").c_str(), &h);
            sqlite3_exec(h, "UPDATE tbl_file_hash SET fhs_value = '100-castle' WHERE fhs_algo = 'rom' AND fhs_gfl_id = (SELECT gfl_id FROM "
                            "tbl_game_file WHERE gfl_path LIKE '%Castlevania.sfc'); UPDATE tbl_game_file SET gfl_state = 'missing' WHERE gfl_path LIKE '%Test.sfc'",
                         nullptr, nullptr, nullptr);
            sqlite3_close(h);
        }
        db::replaceGameList(*u, start);
        const std::vector<db::Entry> favorites = db::entries(*u, "favorites"), recent = db::entries(*u, "recent");
        check(favorites.size() == 1 && favorites[0].path == at && favorites[0].name == "Castlevania", "reused name: put back, the favorite follows");
        // What was started as the copy goes to the copy's ROM; where nothing says what the copy was, one entry is left.
        check(!recent.empty() && recent[0].path == at && recent.size() == (healed ? 1u : 2u) && (healed || recent[1].path == base + "Mega Man.sfc"),
              "reused name: Recently played names each ROM once");
        check(db::lostFiles(*u).empty() && db::files(*u, "SNES").size() == 2, "reused name: nothing is lost, each file once");
        check(db::versionChoices(*u).size() == 1 && db::versionChoices(*u)[0].path == at, "reused name: the chosen version follows");
    }
    {   // A chosen version is found by its file, whatever the game is shown as.
        VersionChoice choice;
        choice.load(dir + "/choice.txt");
        choice.remember("ZX81", "Star Trek (Gemini)", "/b");
        check(choice.lookup("ZX81", "Star Trek", {"/a", "/b"}) == "/b" && choice.lookup("C64", "Star Trek", {"/b"}).empty(),
              "a chosen version is found by its file");
    }

    // A newer release that needs its own writers.
    db::setMeta(*d, "schema.min_writer", "99");
    const std::string newer = dir + "/newer.db";
    db::Database *n = db::open(newer);
    db::setMeta(*n, "schema.min_writer", "99");
    ::rename(newer.c_str(), (dir + "/newer2.db").c_str());
    ::rename((newer + "-wal").c_str(), (dir + "/newer2.db-wal").c_str());
    check(db::open(dir + "/newer2.db") == nullptr, "a file that asks for a newer writer is not opened");
}

}  // namespace moves

// ---- the database groups like the game list, and an older revision keeps what the user had (docs/CURATION.md, 12)

namespace rules {

std::string query(const std::string &file, const std::string &sql) {
    std::string out;
    sqlite3 *h = nullptr;
    sqlite3_open(file.c_str(), &h);
    sqlite3_exec(h, sql.c_str(), [](void *to, int n, char **values, char **) {
        std::string &s = *static_cast<std::string *>(to);
        for (int i = 0; i < n; ++i) s += (s.empty() ? "" : "|") + std::string(values[i] ? values[i] : "");
        return 0;
    }, &out, nullptr);
    sqlite3_close(h);
    return out;
}

void write(const std::string &file, const std::string &text) { std::ofstream(file, std::ios::trunc) << text; }
std::string read(const std::string &file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A game list on the card: one system, the files of its folder.
void gameList(const std::string &card, const std::string &system, const std::vector<std::string> &files) {
    write(card + "/gamesdb/roots.tsv", "0\t" + card + "\tgames/" + system + "\n");
    write(card + "/gamesdb/catalog.tsv", std::string(kGamesDbHeader) + "\n" + system + "\t" + system + "\tComputers\t_Computer/" + system + "\t0\t" + std::to_string(files.size()) +
                                              "\t0\tgames/" + system + "\n");
    std::string list;
    for (const std::string &file : files) list += "0\tgames/" + system + "/" + file + "\n";
    write(card + "/gamesdb/" + system + ".tsv", list);
}

void tests(const std::string &dir) {
    const std::string card = dir + "-rules", file = card + "/pats.db";
    std::system(("rm -rf '" + card + "' && mkdir -p '" + card + "/gamesdb' '" + card + "/games/C64'").c_str());

    db::Database *d = db::open(file);
    const auto games = [&] { return query(file, "SELECT count(*) FROM tbl_game"); };
    const auto gameOf = [&](const std::string &path) { return query(file, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_path = 'games/C64/" + path + "'"); };
    std::vector<std::string> files = {"Turrican/Turrican (Disk 1).d64", "Turrican/Turrican (Disk 2).d64", "a/Tetris.d64", "b/Tetris.d64",
                                      "Elite (USA) (Rev 1).d64", "Elite (Europe) (Beta).d64", "R-Type III (MSU1).d64", "R-Type III - The Third Lightning (USA).d64"};
    gameList(card, "C64", files);
    check(d && dbimport::importGameList(*d, card + "/gamesdb") && games() == "4", "rules: versions, a folder of disks and MSU-1 are one game each");
    check(gameOf("a/Tetris.d64") == gameOf("b/Tetris.d64"), "rules: the same title in two folders is one game, as the list shows it");
    check(query(file, "SELECT gfl_release, gfl_revision FROM tbl_game_file WHERE gfl_path LIKE '%Elite%' ORDER BY gfl_path") == "beta|||1",
          "rules: beta and revision are read from the name");

    const std::string elite = gameOf("Elite (USA) (Rev 1).d64");
    files.push_back("Elite (Japan).d64");
    files.push_back("Tetris (USA).d64");
    gameList(card, "C64", files);
    check(dbimport::importGameList(*d, card + "/gamesdb") && gameOf("Elite (Japan).d64") == elite, "rules: a new version joins its game");
    check(games() == "4" && gameOf("Tetris (USA).d64") == gameOf("a/Tetris.d64"), "rules: a new file joins the game of its title");

    // Every file of a game gone, another one with the title appears: the game, and what the user had on it, stays.
    files = {"other/Elite (PAL).d64"};
    gameList(card, "C64", files);
    check(dbimport::importGameList(*d, card + "/gamesdb") && gameOf("other/Elite (PAL).d64") == elite, "rules: a title brings a gone game back");

    // ---- an older revision: what the user had is written to the files, when the database was in use
    write(card + "/favorites.txt", "C64\t/old/favorite\told\n");
    write(card + "/api.txt", "token=0123456789abcdef0123456789abcdef\nport=8182\n");
    db::List favorites{"favorites", "favorites", "", "", {{"C64", card + "/games/C64/other/Elite (PAL).d64", "Elite"}}};
    check(db::writeList(*d, favorites) && db::setMeta(*d, "import.flatfiles", "done") && db::setMeta(*d, "import.settings", "done") &&
              db::setValue(*d, db::Store::Secrets, "kiosk.pin", "1234") && db::setValue(*d, db::Store::Options, "core.C64", "build1"),
          "rules: a database in use");
    const auto older = [&](const std::string &copy) {   // the same content as a file of revision 6
        query(file, "PRAGMA wal_checkpoint(FULL)");
        std::system(("cp '" + file + "' '" + copy + "'").c_str());
        query(copy, "PRAGMA user_version = 6");
    };
    const std::string on = card + "/on.db";
    older(on);
    storage::useDatabaseForTest(on, card);
    check(db::open(on) && access((on + ".rev6").c_str(), F_OK) == 0, "rules: the older revision is set aside");
    check(read(card + "/favorites.txt").find("other/Elite (PAL).d64") != std::string::npos, "rules: its favorites are in the file");
    check(read(card + "/kiosk.txt") == "pin=1234\n", "rules: and the PIN only the database had");
    check(read(card + "/core-associations.txt").find("C64\tbuild1") != std::string::npos, "rules: and the core choices");
    check(read(card + "/db/flat-before-upgrade/favorites.txt") == "C64\t/old/favorite\told\n", "rules: the files as they were are kept");
    storage::useDatabaseForTest("", "");
    std::system(("rm -rf '" + card + "'").c_str());
}

}  // namespace rules

namespace curation {

// The game list as the GUI builds it from the database: the name rule, then the entries on top.
std::vector<Game> listOf(const std::string &file, const std::string &card, bool organize = true) {
    DbGameDatabase list(file, card + "/work", false);
    list.load();
    GameSystem system;
    system.name = system.dbKey = "C64";
    system.romDirs = {card + "/games/C64"};
    std::vector<Game> games;
    for (const std::string &path : list.shownPathsFor("C64")) {
        Game game;
        game.path = path;
        game.name = gamenames::nameFor(path, false, system.romDirs);
        games.push_back(game);
    }
    if (organize) games = BaseGameLibrary::organizeGames(system, std::move(games));
    games = BaseGameLibrary::applyEntries(system, std::move(games), list.entriesFor("C64"), organize);
    std::sort(games.begin(), games.end(), [](const Game &a, const Game &b) { return a.name != b.name ? a.name < b.name : a.path < b.path; });
    return games;
}
// "Centipede*2|SimCity": the titles, with the number of versions.
std::string shown(const std::string &file, const std::string &card, bool organize = true) {
    std::string out;
    for (const Game &game : listOf(file, card, organize))
        out += (out.empty() ? "" : "|") + game.name + (game.versions.empty() ? "" : "*" + std::to_string(game.versions.size()));
    return out;
}

void tests(const std::string &dir) {
    const std::string card = dir + "-curation", file = card + "/pats.db";
    std::system(("rm -rf '" + card + "' && mkdir -p '" + card + "/gamesdb' '" + card + "/games/C64'").c_str());
    db::Database *d = db::open(file);
    std::vector<std::string> files = {"Centipede.d64", "Centipede (Hack).d64", "Sim City (Europe).d64", "SimCity.d64"};
    const auto scan = [&] {
        rules::gameList(card, "C64", files);
        return dbimport::importGameList(*d, card + "/gamesdb");
    };
    const auto path = [&](const std::string &name) { return card + "/games/C64/" + name; };
    const auto gameOf = [&](const std::string &name) { return rules::query(file, "SELECT gfl_gam_id FROM tbl_game_file WHERE gfl_path = 'games/C64/" + name + "'"); };
    check(d && scan() && shown(file, card) == "Centipede*2|Sim City|SimCity", "curation: three games before");

    const std::string centipede = gameOf("Centipede.d64"), city = gameOf("SimCity.d64"), sim = gameOf("Sim City (Europe).d64");
    db::Change change;
    change.actor = "test";
    db::Change dry = change;
    dry.dryRun = true;
    db::Outcome done;
    const std::string seq = db::curationSeq(*d);

    // ---- rename
    check(db::setGameName(*d, centipede, std::string(121, 'x'), change, done) == db::Curate::BadName &&
              db::setGameName(*d, "0000000000000000", "A", change, done) == db::Curate::NoSuchGame,
          "curation: a name that is too long and an unknown game are refused");
    check(db::setGameName(*d, centipede, "Centipede Deluxe", dry, done) == db::Curate::Done && done.game.title == "Centipede Deluxe" && done.batch.empty() &&
              shown(file, card) == "Centipede*2|Sim City|SimCity" && db::curationSeq(*d) == seq,
          "curation: a dry run of a rename changes nothing");
    check(db::setGameName(*d, centipede, "Centipede Deluxe", change, done) == db::Curate::Done && !done.batch.empty() && db::curationSeq(*d) != seq &&
              shown(file, card) == "Centipede Deluxe*2|Sim City|SimCity",
          "curation: a renamed game is listed by its name");
    const std::vector<Game> renamed = listOf(file, card);
    check(renamed.front().fileName() == "Centipede" && !renamed.front().former.empty() && renamed.front().former.back() == "Centipede",
          "curation: its pictures stay under the old name, and search finds it");
    check(shown(file, card, false) == "Centipede Deluxe|Centipede Deluxe (Hack)|Sim City (Europe)|SimCity", "curation: unorganized, the files keep their tags");
    db::Change old = change;
    old.rev = 0;
    check(db::setGameName(*d, centipede, "Other", old, done) == db::Curate::Stale, "curation: a change based on an old state is refused");
    check(scan() && shown(file, card) == "Centipede Deluxe*2|Sim City|SimCity", "curation: a scan keeps the name");
    check(db::setGameName(*d, centipede, "", change, done) == db::Curate::Done && shown(file, card) == "Centipede*2|Sim City|SimCity",
          "curation: an empty name brings the title back");

    // ---- references to an online source
    const std::string page = "75:120704";
    check(db::setGameRef(*d, sim, "screenscraper", page, dry, done) == db::Curate::Done && done.game.refs.size() == 1 && done.batch.empty(),
          "curation: a dry run of a reference");
    check(db::setGameRef(*d, sim, "screenscraper", page, change, done) == db::Curate::Done && !done.batch.empty(), "curation: a reference is set");
    const std::string referred = done.batch;
    db::CuratedGame with;
    check(scan() && db::curatedGame(*d, sim, with) && with.refs.size() == 1 && with.refs[0].ref == page, "curation: a scan keeps the reference");
    check(db::gameRef(*d, path("Sim City (Europe).d64"), "screenscraper") == page && db::gameRef(*d, path("SimCity.d64"), "screenscraper").empty() &&
              db::gameRef(*d, "/nowhere/x.d64", "screenscraper").empty(),
          "curation: a file finds the reference of its game");
    check(db::setGameRef(*d, sim, "screenscraper", "", change, done) == db::Curate::Done && done.game.refs.empty(), "curation: and it is taken away");
    const std::string cleared = done.batch;
    check(db::undoEdit(*d, cleared, change, done) == db::Curate::Done && done.game.refs.size() == 1, "curation: undoing that brings it back");
    check(db::undoEdit(*d, referred, change, done) == db::Curate::Done && done.game.refs.empty(), "curation: undoing the first takes it away");

    // ---- merge
    db::List favorites{"favorites", "favorites", "", "", {{"C64", path("SimCity.d64"), "SimCity"}, {"C64", path("Sim City (Europe).d64"), "Sim City"}}};
    db::writeList(*d, favorites);
    const auto favoriteCount = [&] { return rules::query(file, "SELECT count(*) FROM tbl_list_entry"); };
    check(db::mergeGames(*d, city, city, "us,eu,jp", change, done) == db::Curate::SameGame, "curation: a game is not added to itself");
    check(db::mergeGames(*d, city, sim, "us,eu,jp", dry, done) == db::Curate::Done && done.game.files.size() == 2 && done.listEntriesRemoved == 1 &&
              favoriteCount() == "2" && shown(file, card) == "Centipede*2|Sim City|SimCity",
          "curation: a dry run of a merge tells what it would do");
    check(db::mergeGames(*d, city, sim, "us,eu,jp", change, done) == db::Curate::Done && shown(file, card) == "Centipede*2|SimCity*2" &&
              favoriteCount() == "1",
          "curation: merged games are one, in a list once");
    const std::string merge = done.batch;
    check(done.preferred == path("SimCity.d64") && done.game.id == city && done.game.mergedIds == std::vector<std::string>{sim},
          "curation: the base stays, and its version becomes preferred");
    db::CuratedGame game;
    check(db::curatedGame(*d, sim, game) && game.id == city, "curation: the added game's id answers with the base");
    check(db::mergeGames(*d, city, sim, "us,eu,jp", change, done) == db::Curate::NoSuchGame, "curation: what was added is gone");
    files.push_back("Sim City (Japan).d64");
    check(scan() && shown(file, card) == "Centipede*2|SimCity*3" && gameOf("Sim City (Japan).d64") == city,
          "curation: a scan keeps the merge, and a new version joins it");

    // ---- a chosen version follows a rename and its undo
    const auto chosenFor = [&](const std::string &title) {
        for (const db::VersionRow &row : db::versionChoices(*d))
            if (row.title == title) return row.path;
        return std::string();
    };
    check(db::setGameName(*d, city, "Sim City Deluxe", change, done) == db::Curate::Done && chosenFor("Sim City Deluxe") == path("SimCity.d64"),
          "curation: the preferred version follows a rename");
    const std::string deluxe = done.batch;
    check(db::undoEdit(*d, deluxe, change, done) == db::Curate::Done && chosenFor("SimCity") == path("SimCity.d64"),
          "curation: and its undo");

    // ---- split
    db::curatedGame(*d, centipede, game);
    std::vector<long long> hack, all;
    for (const db::GameFile &f : game.files) {
        all.push_back(f.file);
        if (f.path == path("Centipede (Hack).d64")) hack.push_back(f.file);
    }
    check(db::splitGame(*d, centipede, all, "", change, done) == db::Curate::NothingLeft &&
              db::splitGame(*d, centipede, {999999}, "", change, done) == db::Curate::NoSuchFile,
          "curation: a split leaves a file, and takes only the game's own");
    check(db::splitGame(*d, centipede, hack, "Centipede Hack", change, done) == db::Curate::Done &&
              shown(file, card) == "Centipede|Centipede Hack|SimCity*3" && done.other.id != centipede && done.other.files.size() == 1,
          "curation: a split makes a second game");
    const std::string split = done.batch, made = done.other.id;
    check(scan() && shown(file, card) == "Centipede|Centipede Hack|SimCity*3" && gameOf("Centipede (Hack).d64") == made, "curation: a scan keeps the split");

    // ---- log and undo
    long total = 0;
    std::vector<db::EditBatch> log = db::edits(*d, "", 0, 50, total);
    check(total == 7 && log.front().kind == "split" && log.back().kind == "rename" && log.back().after == "Centipede Deluxe",
          "curation: the changes are logged, newest first");
    check(db::setGameName(*d, city, "Sim City Classic", change, done) == db::Curate::Done, "curation: (the base is renamed)");
    const std::string later = done.batch;
    check(db::undoEdit(*d, merge, change, done) == db::Curate::ChangedSince, "curation: not undone while a later change is in force");
    check(db::undoEdit(*d, later, change, done) == db::Curate::Done && db::undoEdit(*d, merge, change, done) == db::Curate::Done &&
              shown(file, card) == "Centipede|Centipede Hack|Sim City|SimCity*2" && done.other.id == sim && favoriteCount() == "2",
          "curation: an undone merge gives the game and its favorite back; a file found since stays");
    check(db::undoEdit(*d, merge, change, done) == db::Curate::AlreadyUndone && db::undoEdit(*d, "999", change, done) == db::Curate::NoSuchEdit,
          "curation: undone once");
    check(db::undoEdit(*d, split, change, done) == db::Curate::Done && shown(file, card) == "Centipede*2|Sim City|SimCity*2" &&
              !db::curatedGame(*d, made, game),
          "curation: an undone split is one game again");

    // ---- the preferred version
    db::curatedGame(*d, city, game);
    long long usa = 0, japan = 0;
    for (const db::GameFile &f : game.files) (f.path == path("SimCity.d64") ? usa : japan) = f.file;
    const std::string before = chosenFor("SimCity");
    check(db::setPreferredFile(*d, city, japan, dry, done) == db::Curate::Done && done.preferred == path("Sim City (Japan).d64") && done.batch.empty() &&
              chosenFor("SimCity") == before,
          "curation: a dry run of a preferred version");
    check(db::setPreferredFile(*d, centipede, japan, change, done) == db::Curate::NoSuchFile, "curation: only a file of the game can be preferred");
    check(db::setPreferredFile(*d, city, japan, change, done) == db::Curate::Done && !done.batch.empty() &&
              chosenFor("SimCity") == path("Sim City (Japan).d64") && scan() && chosenFor("SimCity") == path("Sim City (Japan).d64"),
          "curation: a preferred version is kept through a scan");
    const std::string chosen = done.batch;
    check(db::setPreferredFile(*d, city, japan, change, done) == db::Curate::Done && done.batch.empty(), "curation: choosing it again changes nothing");
    log = db::edits(*d, city, 0, 1, total);
    check(log.size() == 1 && log[0].kind == "preferred" && log[0].after == path("Sim City (Japan).d64"), "curation: the choice is logged");
    check(db::setPreferredFile(*d, city, 0, change, done) == db::Curate::Done && chosenFor("SimCity").empty(), "curation: the choice is taken away");
    check(db::undoEdit(*d, done.batch, change, done) == db::Curate::Done && chosenFor("SimCity") == path("Sim City (Japan).d64"),
          "curation: and that is undone");
    check(usa != 0 && db::setVersionChoice(*d, {"C64", "SimCity", path("SimCity.d64")}) &&
              db::undoEdit(*d, chosen, change, done) == db::Curate::ChangedSince && chosenFor("SimCity") == path("SimCity.d64"),
          "curation: a version chosen on the MiSTer since is not overwritten by an undo");
    std::system(("rm -rf '" + card + "'").c_str());
}

// What looks like one game in two, or like several in one.
void suggestionTests(const std::string &dir) {
    const std::string card = dir + "-suggest", file = card + "/pats.db";
    std::system(("rm -rf '" + card + "' && mkdir -p '" + card + "/gamesdb' '" + card + "/games/C64'").c_str());
    db::Database *d = db::open(file);
    rules::gameList(card, "C64",
                    {"Lode Runner (Artis Software) (USA) (Unl).d64", "Lode Runner (Br0derbund) (USA).d64", "Lode Runner (USA, Europe).zip",
                     "Mega Man (USA).d64", "Megaman (MSU1).d64", "R-Type 3 (MSU1).d64", "R-Type III (MSU1).d64", "Simpsons, The (USA).d64",
                     "The Simpsons (Europe) (Beta).d64", "Elite (USA) (Rev 1).d64", "Elite (Europe) (En,Fr) (1st Edition).d64", "Defender (Atarisoft) (USA).d64",
                     "Defender (USA).d64", "Zork (1983)(Infocom).d64", "Zork (1984)(-).d64", "Pitfall (USA).d64", "Pitfall (USA) (Hack).d64"});
    check(d && dbimport::importGameList(*d, card + "/gamesdb"), "suggestions: (a game list)");
    std::map<std::string, db::Suggestion> found;
    for (const db::Suggestion &s : db::suggestions(*d)) found[s.kind + " " + s.games.front().title] = s;
    std::string keys;
    for (const auto &entry : found) keys += entry.first + "|";
    check(keys == "merge Mega Man|merge R-Type III|merge Simpsons, The|split Lode Runner|split Pitfall|",
          "suggestions: alike titles, two publishers and a hack; not one publisher, editions or revisions");
    check(found["merge Mega Man"].reason == "spelling" && found["merge Mega Man"].games[1].title == "Megaman" && !found["merge Mega Man"].bothMsu,
          "suggestions: spelling, the game without MSU-1 as base");
    check(found["merge R-Type III"].reason == "numerals" && found["merge R-Type III"].bothMsu && found["merge Simpsons, The"].reason == "article",
          "suggestions: roman numerals with a warning for two MSU-1 packs, and the article");
    const db::Suggestion lode = found["split Lode Runner"];
    check(lode.reason == "publishers" && lode.groups.size() == 3 && lode.groups[1].label == "Artis Software" &&
              lode.groups[1].name == "Lode Runner (Artis Software)" && lode.groups[1].files.size() == 1 && found["split Pitfall"].reason == "hack",
          "suggestions: a split names the files of each publisher");

    check(db::dismissSuggestion(*d, "m-nothing", true) == db::Curate::NoSuchGame && db::dismissSuggestion(*d, lode.id, true) == db::Curate::Done,
          "suggestions: one is dismissed");
    const auto dismissed = [&](const std::string &id) {
        for (const db::Suggestion &s : db::suggestions(*d))
            if (s.id == id) return s.dismissed;
        return false;
    };
    check(dismissed(lode.id) && db::dismissSuggestion(*d, lode.id, false) == db::Curate::Done && !dismissed(lode.id), "suggestions: and brought back");

    // Carried out, a suggestion is gone; what the user took apart is not proposed to be one again.
    db::Change change;
    change.actor = "test";
    db::Outcome done;
    const db::Suggestion mega = found["merge Mega Man"];
    const auto has = [&](const std::string &kind, const std::string &title) {
        for (const db::Suggestion &s : db::suggestions(*d))
            if (s.kind == kind && s.games.front().title == title) return true;
        return false;
    };
    check(db::mergeGames(*d, mega.games[0].id, mega.games[1].id, "us,eu,jp", change, done) == db::Curate::Done && !has("merge", "Mega Man"),
          "suggestions: a merge takes its suggestion away");
    check(db::splitGame(*d, lode.games[0].id, lode.groups[1].files, "Lode Runner", change, done) == db::Curate::Done && !has("merge", "Lode Runner"),
          "suggestions: the two games of a split are not proposed as one");
    std::system(("rm -rf '" + card + "'").c_str());
}

}  // namespace curation

namespace folders {

void tests(const std::string &dir) {
    const std::string card = dir + "-folders", file = card + "/pats.db";
    std::system(("rm -rf '" + card + "' && mkdir -p '" + card + "/gamesdb' '" + card + "/games/C64'").c_str());
    db::Database *d = db::open(file);
    rules::gameList(card, "C64", {"Demos/Intro.d64", "Europe/Elite (Europe).d64", "Europe/Uridium.d64", "USA/Elite (USA).d64"});
    check(d && dbimport::importGameList(*d, card + "/gamesdb") && curation::shown(file, card) == "Elite*2|Intro|Uridium", "folders: three games before");
    check(db::setSkippedFolders(*d, "C64", {"europe"}) && db::skippedFolders(*d)["C64"].size() == 1, "folders: a rule is kept");
    // Its version elsewhere stays, a game only in the folder leaves.
    check(curation::shown(file, card) == "Elite|Intro", "folders: a left-out folder is not listed");
    DbGameDatabase list(file, card + "/work", false);
    list.load();
    check(list.systems().size() == 1 && list.systems()[0].count == 4 && list.systems()[0].shown() == 2 && list.pathsFor("C64").size() == 4,
          "folders: counted without, the stored list keeps them");
    check(dbimport::importGameList(*d, card + "/gamesdb") && curation::shown(file, card) == "Elite|Intro" && db::lostFiles(*d).empty(),
          "folders: a scan keeps the rule and loses nothing");
    check(db::setSkippedFolders(*d, "C64", {}) && curation::shown(file, card) == "Elite*2|Intro|Uridium", "folders: taken back");

    // Where a cover came from, per game file (CURATION.md, 12.8).
    const std::string usa = card + "/games/C64/USA/Elite (USA).d64", europe = card + "/games/C64/Europe/Elite (Europe).d64";
    db::Cover cover;
    check(!db::coverOf(*d, usa, cover) && !db::coverNoneSince(*d, usa, "eu", 0), "covers: nothing recorded at first");
    check(db::setCoverNone(*d, usa, "eu", 1000) && db::coverNoneSince(*d, usa, "eu", 900) && !db::coverNoneSince(*d, usa, "eu", 1100) &&
          !db::coverNoneSince(*d, usa, "jp", 0), "covers: none of a region, with its time");
    check(db::setCover(*d, usa, {"libretro", "us", false}) && db::setCover(*d, europe, {"user", "", true}) && db::coverOf(*d, usa, cover) &&
          cover.source == "libretro" && cover.region == "us" && !cover.chosen && !db::coverNoneSince(*d, usa, "eu", 0),
          "covers: each version has its own, a new cover forgets the none");
    check(db::setCover(*d, usa, {"screenscraper", "eu", false}) && db::coverOf(*d, usa, cover) && cover.region == "eu" &&
          db::coverOf(*d, europe, cover) && cover.chosen, "covers: replaced, the other one stays");
    check(!db::setCover(*d, card + "/games/C64/Nothing.d64", {"libretro", "us", false}), "covers: a file the database does not know");
    std::system(("rm -rf '" + card + "'").c_str());
}

}  // namespace folders

namespace caches {

ino_t inodeOf(const std::string &file) {
    struct stat st;
    return stat(file.c_str(), &st) == 0 ? st.st_ino : 0;
}

// As after a restart of the machine: the copy in RAM is gone, the card's file is left.
void restart(const std::string &file) {
    db::cache::setFile("");
    for (const char *suffix : {".ram", ".ram-wal", ".ram-shm", ".ram.changed"}) ::unlink((file + suffix).c_str());
    db::cache::setFile(file);
}

void tests(const std::string &dir) {
    const std::string file = dir + "/cache/cache.db";
    mkdir((dir + "/cache").c_str(), 0755);
    db::cache::setFile(file);
    db::cache::Item item;
    check(!db::cache::get("a", "1", item) && db::cache::all("a").empty(), "cache: a new one is empty");
    check(db::cache::put("a", {"1", "s", "eins"}) && db::cache::put("a", {"1", "t", "uno"}) && db::cache::get("a", "1", item) && item.stamp == "t" && item.value == "uno",
          "cache: an entry is replaced");
    check(db::cache::putAll("a", {{"2", "", "zwei"}}) && db::cache::put("b", {"1", "", "other"}) && db::cache::all("a").size() == 2, "cache: kept by name and key");
    check(db::cache::replace("a", {{"3", "", "drei"}}) && db::cache::all("a").size() == 1 && db::cache::all("b").size() == 1, "cache: replacing one name leaves the others");
    check(db::cache::clear("a") && db::cache::all("a").empty() && db::cache::all("b").size() == 1, "cache: so does clearing it");

    check(!exists(file), "cache: changes stay in RAM");
    check(db::cache::persist() && exists(file), "cache: persist writes the card");
    const ino_t written = inodeOf(file);
    check(db::cache::put("b", {"1", "", "other"}) && db::cache::replace("b", {{"1", "", "other"}}) && db::cache::persist() && inodeOf(file) == written,
          "cache: nothing changed, the card is left alone");
    restart(file);
    check(db::cache::get("b", "1", item) && item.value == "other", "cache: after a restart it comes from the card");

    check(db::cache::clearAll() && !exists(file) && db::cache::all("b").empty() && db::cache::put("b", {"1", "", "again"}) && db::cache::persist(),
          "cache: all of it can be cleared and used again");

    db::cache::setFile("");
    sqlite3 *other = nullptr;
    check(sqlite3_open(file.c_str(), &other) == SQLITE_OK && sqlite3_exec(other, "PRAGMA user_version = 99", nullptr, nullptr, nullptr) == SQLITE_OK,
          "cache: (a file of another layout)");
    sqlite3_close(other);
    restart(file);
    check(db::cache::all("b").empty() && db::cache::put("b", {"1", "", "one"}), "cache: another layout is emptied, not migrated");

    db::cache::setFile("");
    std::ofstream(file, std::ios::trunc) << std::string(8192, 'x');
    restart(file);
    check(db::cache::all("b").empty() && db::cache::put("b", {"1", "", "one"}) && db::cache::get("b", "1", item), "cache: a damaged file is made anew");

    db::cache::setFile(dir + "/nowhere/at/all/cache.db");
    check(!db::cache::put("a", {"1", "", ""}) && db::cache::all("a").empty() && !db::cache::clearAll(), "cache: without a card folder nothing is kept and nothing breaks");
    db::cache::setFile("");
}

}  // namespace caches

int main() {
    char pattern[] = "/tmp/mister-database-XXXXXX";
    const std::string dir = mkdtemp(pattern);
    const std::string file = dir + "/pats.db", backups = db::backupDirectory(file);

    check(favorite(file, "one"), "a new database takes a favorite");
    check(db::check(file) == db::Health::Ok, "it passes the check");
    {   // what tells the API service to read the library again (the other spelling of the path gives a second connection)
        db::Database *mine = db::open(file), *other = db::open(dir + "/./pats.db");
        const std::string before = db::changeStamp(*mine);
        db::setMeta(*mine, "test.own", "1");
        check(db::changeStamp(*mine) == before, "the change stamp stays with the connection's own writes");
        db::setMeta(*other, "test.other", "1");
        check(db::changeStamp(*mine) != before, "and changes with another writer's");
    }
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
    const std::string usb = dir + "/usb0/mister-pat-backups/database";
    check(db::mirrorBackups(file, {usb}, nullptr) && names(usb, ".db").size() == 1, "the newest backup goes to a drive");
    check(db::mirrorBackups(file, {usb}, nullptr) && names(usb, ".db").size() == 1 && names(usb, ".tmp").empty(), "once");
    check(!db::mirrorBackups(file, {file + "/not-a-folder"}, nullptr), "a drive that takes nothing is reported");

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
        job.start(other, [&] { return std::vector<std::string>{dir + "/usb1/database"}; });
        job.wait();
    }
    check(names(backups, "job-").size() == (std::time(nullptr) >= 1767225600 ? 1u : 0u), "the job makes today's backup");
    check(names(dir + "/usb1/database", "job-").size() == names(backups, "job-").size(), "and puts it on the drive");

    check(db::preMigrationBackup(other, "0001_a") && db::preMigrationBackup(other, "0002_b") && db::preMigrationBackup(other, "0003_c") &&
              db::preMigrationBackup(other, "0004_d"),
          "copies before migrations are made");
    check(names(backups, "job.pre-").size() == 3 && !exists(backups + "/job.pre-0001_a.db"), "the last three are kept");

    // ---- settings (milestone 2)
    const std::string flat = dir + "/flat";
    mkdir(flat.c_str(), 0755);
    auto put = [&](const char *name, const char *text) { std::ofstream(flat + "/" + name, std::ios::trunc) << text; };
    auto slurp = [](const std::string &path) {
        std::ifstream in(path);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    put("preferences.txt", "showGamesTab=0\r\nuse24HourClock=0\ncolorTheme=Neon Night\n");
    put("hidden-systems.txt", "SNES\nMega Drive\n");
    put("core-associations.txt", "mister-pat core-associations 1\ngba\t_Console/GBA (DB9)\n");
    db::Database *d = db::open(dir + "/settings.db");
    check(d && !dbimport::settingsTakenOver(*d) && dbimport::settings(*d, flat) && dbimport::settingsTakenOver(*d), "the settings are taken over");
    std::map<std::string, std::string> found;
    check(db::values(*d, db::Store::Options, "ui.", found) && found["ui.show_games_tab"] == "0" && found["ui.use24_hour_clock"] == "0" &&
              found["ui.color_theme"] == "Neon Night" && found["ui.check_for_updates"] == "0",
          "one option per line, an old file's update check stays off");
    check(db::values(*d, db::Store::Options, "hidden_system.", found) && found.size() == 2 && found.count("hidden_system.Mega Drive"), "hidden systems");
    check(db::values(*d, db::Store::Options, "core.", found) && found["core.gba"] == "_Console/GBA (DB9)", "core choices");
    put("preferences.txt", "darkMode=0\n");
    check(dbimport::settings(*d, flat) && db::values(*d, db::Store::Options, "ui.dark_mode", found) && found.empty(), "only once");
    const std::string out = dir + "/out";
    mkdir(out.c_str(), 0755);
    check(db::setValue(*d, db::Store::Secrets, "tgdb.api_key", "abc") && dbimport::exportSettings(*d, out), "exported for the backup");
    check(slurp(out + "/preferences.txt").find("use24HourClock=0\n") != std::string::npos && slurp(out + "/hidden-systems.txt") == "Mega Drive\nSNES\n" &&
              slurp(out + "/thegamesdb-settings.ini") == "apikey=\"abc\"\n" && slurp(out + "/screenscraper-fr-settings.ini").empty(),
          "in the files' form");
    std::ofstream(dir + "/restored") << "preferences.txt\nhidden-systems.txt\n";
    put("hidden-systems.txt", "NES\n");
    check(dbimport::restored(*d, dir + "/restored", flat) && db::values(*d, db::Store::Options, "ui.", found) && found.count("ui.dark_mode") &&
              !found.count("ui.show_games_tab") && db::values(*d, db::Store::Options, "hidden_system.", found) && found.size() == 1 && !exists(dir + "/restored"),
          "a restored backup replaces them");

    check(storage::changedByHand(*d, "x", "one") && !storage::changedByHand(*d, "x", "one") && storage::changedByHand(*d, "x", ""), "a hand edit is seen once");

    // A database that cannot be opened leaves the flat files in charge.
    storage::useDatabaseForTest(dir);   // a folder, so no database
    check(db::open(dir) == nullptr && db::open(dir) == nullptr, "a folder is not a database");
    storage::useDatabaseForTest(dir + "/stores.db");
    {
        Preferences preferences;
        preferences.load();
        check(preferences.checkForUpdates(), "a new installation has the defaults");
        preferences.setShowGamesTab(false);
        preferences.setFontSizeScale(130);
        Preferences again;
        again.load();
        check(!again.showGamesTab() && again.fontSizeScale() == 130 && again.checkForUpdates(), "preferences come back from the database");
        HiddenSystems hidden, reread;
        hidden.load();
        hidden.toggle("SNES");
        reread.load();
        check(reread.contains("SNES"), "hidden systems too");
        check(ScreenScraperSettings::save("SCREENSCRAPER_SSID", "a \"b\"") && ScreenScraperSettings::load().userId == "a \"b\"", "and a login");
    }

    // ---- the files a user may edit by hand
    const std::string card = dir + "/card";
    mkdir(card.c_str(), 0755);
    auto hand = [&](const char *name, const char *text) { std::ofstream(card + "/" + name, std::ios::trunc) << text; };
    const std::string api = card + "/api.txt", kioskFile = card + "/kiosk.txt";
    hand("api.txt", "token=K7M29QXA\nport=8123\ncontrol=1\n");
    hand("kiosk.txt", "pin=1234\n");
    storage::useDatabaseForTest(dir + "/kept.db", card);
    api::ApiConfig config;
    check(api::loadConfig(api, config) == api::LoadResult::Ok && config.port == 8123 && config.allowControl, "api.txt is taken over");
    config.port = 9000;
    check(api::saveConfig(api, config) && slurp(api).find("8123") != std::string::npos && api::loadConfig(api, config) == api::LoadResult::Ok && config.port == 9000,
          "a change goes to the database, the file stays as it was");
    KioskLock kiosk(kioskFile);
    check(kiosk.check("1234") && kiosk.enable("4321") && kiosk.check("4321"), "the PIN too");
    unlink(kioskFile.c_str());
    KioskLock removed(kioskFile);
    check(!removed.enabled(), "removing the file switches kiosk mode off");
    check(removed.enable("1111") && access(kioskFile.c_str(), F_OK) != 0, "on again, without a file");
    hand("kiosk.txt", "");
    KioskLock touched(kioskFile);
    check(!touched.enabled(), "an empty file made by hand switches it off");
    hand("api.txt", "token=AAAA2222\nport=8200\n");
    check(api::loadConfig(api, config) == api::LoadResult::Ok && config.port == 8200, "an edit by hand wins");
    {
        // The other process holds the database (a scan writing its list): a kept file is still read at once, and a change waits.
        sqlite3 *other = nullptr;
        sqlite3_open((dir + "/kept.db").c_str(), &other);
        const auto hold = [other](int seconds) {
            sqlite3_exec(other, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
            return std::thread([other, seconds] {
                std::this_thread::sleep_for(std::chrono::seconds(seconds));
                sqlite3_exec(other, "COMMIT", nullptr, nullptr, nullptr);
            });
        };
        std::thread release = hold(3);
        const auto started = std::chrono::steady_clock::now();
        check(api::loadConfig(api, config) == api::LoadResult::Ok && config.port == 8200 &&
              std::chrono::steady_clock::now() - started < std::chrono::seconds(1), "reading a kept file takes no write lock");
        release.join();
        release = hold(7);
        config.port = 8300;
        check(api::saveConfig(api, config) && api::loadConfig(api, config) == api::LoadResult::Ok && config.port == 8300,
              "a change waits for a long write instead of failing");
        release.join();
        sqlite3_close(other);
    }
    unlink(api.c_str());
    check(api::loadConfig(api, config) == api::LoadResult::Missing, "no file any more: the API is off");
    std::string text;
    bool exists = false;
    hand("systems.conf", "# comment\nSega CD 2 s\nPSX 1\n");
    check(keptfile::read(card + "/systems.conf", exists, text) && exists && text == "PSX 1 f\nSega CD 2 s\n", "the slot overrides");

    // ---- games, files and regions (revision 5)
    {
        const std::string games = dir + "/games.db";
        db::Database *g = db::open(games);
        db::GameList list;
        list.roots = {{"/media/fat", "games"}, {"/media/usb0", "games"}};
        list.systems = {{"SNES", "SNES", "Consoles", "", "games/SNES", 1, 3, false}};
        auto rom = [](int root, const char *name) {
            db::FileRow row;
            row.rootId = root;
            row.path = std::string("games/SNES/") + name;
            std::vector<std::string> labels;
            row.title = gamenames::versionTitle(gamenames::nameFor(row.path, false, {}), &labels);
            row.titleKey = gamenames::versionKey(row.title);
            row.region = gamenames::regionsOf(labels);
            return row;
        };
        list.lists["SNES"] = {rom(1, "Zelda (Europe).sfc"), rom(1, "Zelda (USA).sfc"), rom(1, "Columns (USA, Europe).sfc")};
        float last = -1.0f;
        bool rising = true;
        check(g && db::replaceGameList(*g, list, [&](float done) { rising = rising && done >= last && done <= 1.0f; last = done; }) && db::files(*g, "SNES").size() == 3 && db::systems(*g).size() == 1, "a game list is stored and read back");
        check(rising && last >= 0.0f, "writing the lists reports a rising progress");
        auto query = [&](const std::string &sql) {
            sqlite3 *h = nullptr;
            std::string out;
            sqlite3_open(games.c_str(), &h);
            sqlite3_stmt *st = nullptr;
            sqlite3_prepare_v2(h, sql.c_str(), -1, &st, nullptr);
            while (sqlite3_step(st) == SQLITE_ROW) out += std::string(out.empty() ? "" : "|") + reinterpret_cast<const char *>(sqlite3_column_text(st, 0));
            sqlite3_finalize(st);
            sqlite3_close(h);
            return out;
        };
        check(query("SELECT count(*) FROM tbl_game") == "2" && query("SELECT count(*) FROM tbl_work") == "2", "two regions of a title are one game");
        check(query("SELECT gfl_region FROM tbl_game_file ORDER BY gfl_sort") == "eu|us|us,eu", "each file has its region, a mixed one both");
        const std::string zelda = query("SELECT DISTINCT gam_id FROM tbl_game JOIN tbl_game_title ON gtt_gam_id = gam_id WHERE gtt_title = 'Zelda'");
        check(query("SELECT gtt_seq || ' ' || gtt_region || ' ' || gtt_title FROM tbl_game_title WHERE gtt_gam_id = '" + zelda + "' ORDER BY gtt_seq") ==
                  "0 eu Zelda|1 us Zelda", "a game has one numbered name per region of its files");
        const std::string usa = "/media/usb0/games/SNES/Zelda (USA).sfc";
        check(db::writeList(*g, {"favorites", "favorites", "", "", {{"SNES", usa, "Zelda"}}}) && db::entries(*g, "favorites")[0].path == usa &&
                  query("SELECT lse_gam_id FROM tbl_list_entry") == zelda,
              "a favorite hangs on the game and keeps its path");
        check(db::writeList(*g, {"ab12cd34", "playlist", "Co-Op", "people", {}}) && db::lists(*g, "playlist")[0].icon == "people", "a playlist keeps its icon");
        check(db::setVersionChoice(*g, {"SNES", "Zelda", usa}) && db::versionChoices(*g).size() == 1 && db::versionChoices(*g)[0].path == usa &&
                  query("SELECT prp_owner FROM tbl_prop WHERE prp_name = 'preferred_file'") == zelda,
              "a version choice is the game's preferred file");
        const std::string ids = query("SELECT gam_id FROM tbl_game ORDER BY gam_id");
        const std::string changes = db::meta(*g, "change.seq");
        check(db::replaceGameList(*g, list) && db::meta(*g, "change.seq") == changes, "the same list again writes nothing");
        list.lists["SNES"].erase(list.lists["SNES"].begin() + 1);
        std::swap(list.roots[0], list.roots[1]);
        for (db::FileRow &row : list.lists["SNES"]) row.rootId = 0;
        list.systems[0].rootId = 0;
        check(db::replaceGameList(*g, list) && db::files(*g, "SNES").size() == 2 && query("SELECT gam_id FROM tbl_game ORDER BY gam_id") == ids &&
                  query("SELECT gfl_state FROM tbl_game_file ORDER BY gfl_id") == "ok|missing|ok" && query("SELECT count(*) FROM tbl_game_file") == "3",
              "a file that is gone is marked, ids stay, a drive keeps its number");
        check(db::entries(*g, "favorites")[0].path == usa, "the favorite still names the same file");

        {   // A file that could not be read at first gives its game the id of its content once it can be read.
            const std::string late = dir + "/late.db", fresh = dir + "/fresh.db";
            db::Database *l = db::open(late);
            db::GameList unread = list;
            unread.lists["SNES"] = {list.lists["SNES"].front()};
            db::replaceGameList(*l, unread);
            auto of = [&](const std::string &file, const std::string &sql) {
                sqlite3 *h = nullptr;
                std::string out;
                sqlite3_open(file.c_str(), &h);
                sqlite3_stmt *st = nullptr;
                sqlite3_prepare_v2(h, sql.c_str(), -1, &st, nullptr);
                while (sqlite3_step(st) == SQLITE_ROW) out += std::string(out.empty() ? "" : "|") + reinterpret_cast<const char *>(sqlite3_column_text(st, 0));
                sqlite3_finalize(st);
                sqlite3_close(h);
                return out;
            };
            const std::string byTitle = of(late, "SELECT gam_id FROM tbl_game");
            const std::string path = list.roots[0].path + "/games/SNES/" + unread.lists["SNES"][0].path.substr(unread.lists["SNES"][0].path.find_last_of('/') + 1);
            db::writeList(*l, {"favorites", "favorites", "", "", {{"SNES", path, "Zelda"}}});
            db::setVersionChoice(*l, {"SNES", unread.lists["SNES"][0].title, path});
            db::GameList read = unread;
            read.lists["SNES"][0].romId = "8192-1234abcd";
            check(db::replaceGameList(*l, read), "a file read for the first time is taken up");
            db::Database *f = db::open(fresh);
            db::replaceGameList(*f, read);
            const std::string byContent = of(late, "SELECT gam_id FROM tbl_game");
            check(byContent != byTitle && byContent == of(fresh, "SELECT gam_id FROM tbl_game"), "the game gets the id a new database gives it");
            check(of(late, "SELECT gfl_gam_id FROM tbl_game_file") == byContent && of(late, "SELECT gtt_gam_id FROM tbl_game_title") == byContent &&
                      of(late, "SELECT wrk_id FROM tbl_work") == byContent && of(late, "SELECT gam_wrk_id FROM tbl_game") == byContent,
                  "its file, title and work follow");
            check(of(late, "SELECT lse_gam_id FROM tbl_list_entry") == byContent && of(late, "SELECT prp_owner FROM tbl_prop WHERE prp_name = 'preferred_file'") == byContent,
                  "the favorite and the chosen version follow");
            read.lists["SNES"][0].romId = "9000-ffffffff";
            db::replaceGameList(*l, read);
            check(of(late, "SELECT gam_id FROM tbl_game") == byContent, "an id made of content stays when the file changes");
        }

        const std::string old = dir + "/old.db";
        sqlite3 *h = nullptr;
        sqlite3_open(old.c_str(), &h);
        sqlite3_exec(h, "CREATE TABLE tbl_x (x); PRAGMA user_version = 3", nullptr, nullptr, nullptr);
        sqlite3_close(h);
        db::Database *fresh = db::open(old);
        check(fresh && db::schemaVersion(*fresh) == db::supportedSchemaVersion() && access((old + ".rev3").c_str(), F_OK) == 0, "an older revision is set aside, not migrated");
    }

    std::system(("rm -rf '" + dir + "'").c_str());
    std::printf("\n%s\n", failures ? "database: FAILED" : "database: all passed");
    moves::tests(dir);
    rules::tests(dir);
    curation::tests(dir);
    folders::tests(dir);
    curation::suggestionTests(dir);
    caches::tests(dir);
    return failures ? 1 : 0;
}
