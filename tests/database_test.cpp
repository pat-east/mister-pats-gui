#include <map>
#include <iterator>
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

#include "DbImport.h"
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
    unlink(api.c_str());
    check(api::loadConfig(api, config) == api::LoadResult::Missing, "no file any more: the API is off");
    std::string text;
    bool exists = false;
    hand("systems.conf", "# comment\nSega CD 2 s\nPSX 1\n");
    check(keptfile::read(card + "/systems.conf", exists, text) && exists && text == "PSX 1 f\nSega CD 2 s\n", "the slot overrides");

    std::system(("rm -rf '" + dir + "'").c_str());
    std::printf("\n%s\n", failures ? "database: FAILED" : "database: all passed");
    return failures ? 1 : 0;
}
