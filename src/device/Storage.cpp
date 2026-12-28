#include "Storage.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>

#include "DbImport.h"
#include "KeptFile.h"
#include "SettingsText.h"
#include "db/Backup.h"

namespace storage {
namespace {
int latched = -1;                 // -1: not latched
bool unavailable = false;         // at latch(): the switch is on, the database cannot be opened
thread_local int flatOnly = 0;
std::string testDatabase;         // set by tests
std::string testDirectory;

// ---- the hand-editable files (KeptFile.h)

enum class Kept { None, Api, Port, Kiosk, Slots };

Kept keptKind(const std::string &file) {
    const std::string root = (testDirectory.empty() ? std::string(MISTER_PAT_ROOT) : testDirectory) + "/";
    if (file == root + "api.txt") return Kept::Api;
    if (file == root + "api-port.txt") return Kept::Port;
    if (file == root + "kiosk.txt") return Kept::Kiosk;
    if (file == root + "systems.conf") return Kept::Slots;
    return Kept::None;
}

// The prefix of a kind's entries, in the options and (the token, the PIN) in the secrets.
const char *prefixOf(Kept kind) {
    return kind == Kept::Api ? "api." : kind == Kept::Port ? "api_port." : kind == Kept::Kiosk ? "kiosk." : settingstext::kSlots;
}

bool storeKept(db::Database &d, Kept kind, const std::string &text) {
    std::map<std::string, std::string> options, secrets;
    if (kind == Kept::Api) {
        options = settingstext::pairs(text, "api.");
        const auto token = options.find("api.token");
        if (token != options.end()) { secrets.insert(*token); options.erase(token); }
    } else if (kind == Kept::Port) {
        const std::string port = settingstext::trim(text.substr(0, text.find('\n')));
        if (!port.empty()) options["api_port.saved"] = port;
    } else if (kind == Kept::Kiosk) {
        secrets = settingstext::pairs(text, "kiosk.");
    } else {
        std::string name;
        int index;
        char type;
        for (size_t at = 0, end; at < text.size(); at = end + 1) {
            end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            if (settingstext::slotLine(text.substr(at, end - at), name, index, type))
                options[settingstext::kSlots + name] = std::to_string(index) + " " + type;
        }
    }
    db::Transaction transaction(d);
    return transaction.ok() && db::replaceValues(d, db::Store::Options, prefixOf(kind), options) &&
           db::replaceValues(d, db::Store::Secrets, prefixOf(kind), secrets) && transaction.commit();
}

// The database for a kept file, after a file that was created, edited, touched or removed by hand has been taken over. Null: the file counts.
db::Database *keptDatabase(const std::string &file, Kept kind) {
    if (kind == Kept::None) return nullptr;
    db::Database *d = settings(file, file.c_str());
    if (!d) return nullptr;
    std::string now, content;   // `now`: empty without a file, else its time, size and content, so that "touch" counts
    struct stat st;
    if (stat(file.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size <= 65536) {
        std::ifstream in(file);
        content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        now = std::to_string(static_cast<long long>(st.st_mtime)) + ":" + std::to_string(static_cast<long long>(st.st_size)) + ":" + content;
    }
    db::Transaction transaction(*d);
    if (!transaction.ok()) return nullptr;
    if (changedByHand(*d, "file." + file.substr(file.find_last_of('/') + 1), now) && !storeKept(*d, kind, content)) return nullptr;
    return transaction.commit() ? d : nullptr;
}

bool keptRead(const std::string &file, bool &exists, std::string &text) {
    const Kept kind = keptKind(file);
    db::Database *d = keptDatabase(file, kind);
    std::map<std::string, std::string> options, secrets;
    if (!d || !db::values(*d, db::Store::Options, prefixOf(kind), options) || !db::values(*d, db::Store::Secrets, prefixOf(kind), secrets)) return false;
    exists = !options.empty() || !secrets.empty();
    text.clear();
    const size_t skip = std::string(prefixOf(kind)).size();
    for (const auto *entries : {&secrets, &options})
        for (const auto &entry : *entries) {
            const std::string name = entry.first.substr(skip);
            if (kind == Kept::Port) text += entry.second + "\n";
            else if (kind == Kept::Slots) text += name + " " + entry.second + "\n";
            else text += name + "=" + entry.second + "\n";
        }
    return true;
}

bool keptWrite(const std::string &file, const std::string &text) {
    const Kept kind = keptKind(file);
    db::Database *d = keptDatabase(file, kind);
    return d && storeKept(*d, kind, text);
}

bool keptRemove(const std::string &file) { return keptWrite(file, std::string()); }

const keptfile::Store kKeptStore = {keptRead, keptWrite, keptRemove};
const bool kKeptRegistered = (keptfile::store() = &kKeptStore, true);
}  // namespace

bool switchSet(const std::string &developerModeFile, const std::string &switchFile) {
    return access(developerModeFile.c_str(), F_OK) == 0 && access(switchFile.c_str(), F_OK) == 0;
}

bool migrationPending() {
    if (!switchSet()) return false;
    db::Database *d = db::open(kDatabaseFile);
    if (!d || dbimport::takenOver(*d)) return false;
    return access(MISTER_PAT_ROOT "/gamesdb/catalog.tsv", F_OK) == 0 || access(MISTER_PAT_ROOT "/favorites.txt", F_OK) == 0;
}

bool migrate(const std::function<void(float)> &progress) {
    db::Database *d = db::open(testDatabase.empty() ? std::string(kDatabaseFile) : testDatabase);
    return d && dbimport::flatFiles(*d, progress) && dbimport::settings(*d);
}

void repairDatabase() {
    constexpr const char *kChecked = "/tmp/mister-pat-database-checked";
    if (!switchSet() || access(kChecked, F_OK) == 0) return;
    db::repair(kDatabaseFile, std::time(nullptr));
    if (FILE *marker = std::fopen(kChecked, "w")) std::fclose(marker);
}

namespace {
bool opens() { return db::open(testDatabase.empty() ? std::string(kDatabaseFile) : testDatabase) != nullptr; }
}  // namespace

void latch() {
    unavailable = switchSet() && !opens();
    latched = switchSet() && !unavailable && !migrationPending() ? 1 : 0;
}

bool databaseUnavailable() { return unavailable; }

bool useSqlite() {
    if (!testDatabase.empty()) return true;
    return latched >= 0 ? latched == 1 : switchSet() && opens() && !migrationPending();
}

db::Database *database() {
    db::Database *d = db::open(testDatabase.empty() ? std::string(kDatabaseFile) : testDatabase);
    if (!d) return d;
    dbimport::flatFiles(*d);
    dbimport::settings(*d);
    if (testDatabase.empty()) dbimport::restored(*d, MISTER_PAT_ROOT "/db/restored", MISTER_PAT_ROOT);
    return d;
}

std::string backupLists() {
    if (!useSqlite()) return {};
    const std::string directory = "/tmp/mister-pat-backup-lists";
    mkdir(directory.c_str(), 0700);
    db::Database *d = database();
    return d && dbimport::exportLists(*d, directory) && dbimport::exportSettings(*d, directory) ? directory : std::string();
}

bool inDatabase(const std::string &file, const char *deviceFile) { return flatOnly == 0 && file == deviceFile && useSqlite(); }

db::Database *settings(const std::string &file, const char *deviceFile) {
    if (!inDatabase(file, deviceFile)) return nullptr;
    db::Database *d = database();
    return d && dbimport::settingsTakenOver(*d) ? d : nullptr;
}

bool changedByHand(db::Database &database, const std::string &name, const std::string &fileValue) {
    const std::string seen = "seen." + name;
    std::map<std::string, std::string> found;
    if (!db::values(database, db::Store::Secrets, seen, found)) return false;
    if (found[seen] == fileValue) return false;
    return db::setValue(database, db::Store::Secrets, seen, fileValue);
}

void useDatabaseForTest(const std::string &databaseFile, const std::string &directory) {
    testDatabase = databaseFile;
    testDirectory = directory;
}

FlatFilesOnly::FlatFilesOnly() { ++flatOnly; }
FlatFilesOnly::~FlatFilesOnly() { --flatOnly; }

}  // namespace storage
