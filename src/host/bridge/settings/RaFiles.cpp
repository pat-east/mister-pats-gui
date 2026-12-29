#include "bridge/settings/RaFiles.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "SafeFileWrite.h"
#include "Storage.h"

namespace RaFiles {
namespace {

bool readText(const std::string &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

std::vector<std::string> splitLines(const std::string &text) {
    std::vector<std::string> lines;
    std::string line;
    for (char c : text) {
        if (c == '\n') { lines.push_back(line); line.clear(); }
        else line += c;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// "key=value" with the key as written; false for a comment, an empty line or a line without '='.
bool splitKeyValue(const std::string &rawLine, std::string &key, std::string &value) {
    std::string line = rawLine;
    while (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') return false;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return false;
    key = line.substr(0, eq);
    size_t start = eq + 1;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;   // the RA Main trims leading blanks
    value = line.substr(start);
    return true;
}

bool hasBreak(const std::string &v) { return v.find('\n') != std::string::npos || v.find('\r') != std::string::npos || v.find('\0') != std::string::npos; }

// ---- the database side: the login, the account record, the Web API key and the saved profile. retroachievements.cfg stays, because the
// RA Main reads it: it is written from the database, and a hand edit of it is taken over.

constexpr const char *kImported = "import.retroachievements";

bool readCredentialFile(const std::string &path, Credentials &out) {
    std::string text;
    if (!readText(path, text)) return false;
    const std::string none = "\1";
    if (optionValue(text, "username", none) == none && optionValue(text, "password", none) == none) return false;
    out = parseCredentials(text);
    return true;
}

std::string credentialsSeen(const Credentials &c) { return c.user + "\n" + c.password; }

bool storeCredentials(db::Database &d, const std::string &user, const std::string &password) {
    return db::setValue(d, db::Store::Secrets, "ra.user", user) && db::setValue(d, db::Store::Secrets, "ra.password", password);
}

bool storeAccount(db::Database &d, const AccountRecord &r) {
    std::map<std::string, std::string> entries;
    if (!r.user.empty()) {
        entries["ra.account.user"] = r.user;
        if (r.score >= 0) entries["ra.account.score"] = std::to_string(r.score);
        if (r.softcoreScore >= 0) entries["ra.account.softcore"] = std::to_string(r.softcoreScore);
    }
    return db::replaceValues(d, db::Store::Options, "ra.account.", entries);
}

// Null: the flat files are what counts. The first call takes the account record and the saved profile over.
db::Database *kept(const Paths &paths) {
    const std::string device = Paths().directory;
    db::Database *d = storage::settings(paths.directory, device.c_str());
    if (!d || !db::meta(*d, kImported).empty()) return d;
    std::string account, profile;
    bool ok = true;
    if (readText(paths.account, account)) ok = storeAccount(*d, parseAccount(account));
    if (ok && readText(paths.profileCache, profile)) ok = db::setProp(*d, "ra", "profile", "summary", profile);
    return ok && db::setMeta(*d, kImported, "done") ? d : nullptr;
}

}  // namespace

std::string raCoreFor(const std::string &core) {
    const size_t slash = core.find_last_of('/');
    std::string name = slash == std::string::npos ? core : core.substr(slash + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    // A list may name the core of one release ("_Console/SNES_20260823", "SNES_20261024_eb276a7_DB9"): the core is what stands before the date.
    for (size_t i = 1; i + 9 <= name.size(); ++i)
        if (name[i] == '_' && (i + 9 == name.size() || name[i + 9] == '_') && name.find_first_not_of("0123456789", i + 1) >= i + 9) {
            name.resize(i);
            break;
        }
    static const struct { const char *stock, *ra; } kMap[] = {
        {"nes", "NES"}, {"snes", "SNES"}, {"megadrive", "MegaDrive"}, {"genesis", "MegaDrive"}, {"gba", "GBA"}, {"gameboy", "Gameboy"},
        {"sms", "SMS"}, {"n64", "N64"}, {"psx", "PSX"}, {"megacd", "MegaCD"}, {"neogeo", "NeoGeo"}, {"tgfx16", "TurboGrafx16"},
        {"tgfx16-cd", "TurboGrafx16"}, {"s32x", "S32X"}, {"atari7800", "Atari7800"}, {"saturn", "Saturn"}, {"virtualboy", "VirtualBoy"}};
    for (const auto &row : kMap)
        if (name == row.stock) return row.ra;
    return std::string();
}

bool fileContains(const std::string &path, const std::string &needle) {
    if (needle.empty()) return true;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const size_t chunk = 64 * 1024;
    std::vector<char> buffer(chunk + needle.size());
    size_t keep = 0;
    while (in) {
        in.read(buffer.data() + keep, std::streamsize(chunk));
        const size_t got = size_t(in.gcount());
        if (got == 0) break;
        const size_t total = keep + got;
        if (total >= needle.size() &&
            std::search(buffer.begin(), buffer.begin() + std::ptrdiff_t(total), needle.begin(), needle.end()) != buffer.begin() + std::ptrdiff_t(total))
            return true;
        keep = std::min(needle.size() - 1, total);
        std::copy(buffer.begin() + std::ptrdiff_t(total - keep), buffer.begin() + std::ptrdiff_t(total), buffer.begin());
    }
    return false;
}

Credentials parseCredentials(const std::string &text) {
    Credentials c;
    for (const std::string &line : splitLines(text)) {
        std::string key, value;
        if (!splitKeyValue(line, key, value)) continue;
        if (strcasecmp(key.c_str(), "username") == 0) c.user = value;
        else if (strcasecmp(key.c_str(), "password") == 0) c.password = value;
    }
    return c;
}

bool passwordUsable(const std::string &password, std::string &error) {
    if (hasBreak(password)) { error = "the password contains a line break"; return false; }
    if (!password.empty() && (password[0] == ' ' || password[0] == '\t')) { error = "a password that starts with a space cannot be stored"; return false; }
    return true;
}

bool applyCredentials(const std::string &text, const std::string &user, const std::string &password, std::string &out, std::string &error) {
    if (hasBreak(user)) { error = "the user name contains a line break"; return false; }
    if (!password.empty() && !passwordUsable(password, error)) return false;
    std::vector<std::string> lines = splitLines(text);
    bool haveUser = false, havePassword = false;
    for (std::string &line : lines) {
        std::string key, value;
        if (!splitKeyValue(line, key, value)) continue;
        const bool crlf = !line.empty() && line.back() == '\r';
        if (strcasecmp(key.c_str(), "username") == 0 && !haveUser) { line = key + "=" + user + (crlf ? "\r" : ""); haveUser = true; }
        else if (strcasecmp(key.c_str(), "password") == 0 && !havePassword) { line = key + "=" + password + (crlf ? "\r" : ""); havePassword = true; }
    }
    if (!haveUser) lines.push_back("username=" + user);
    if (!havePassword) lines.push_back("password=" + password);
    out.clear();
    for (const std::string &line : lines) out += line + "\n";
    return true;
}

std::string optionValue(const std::string &text, const std::string &key, const std::string &fallback) {
    for (const std::string &line : splitLines(text)) {
        std::string k, v;
        if (!splitKeyValue(line, k, v)) continue;
        if (strcasecmp(k.c_str(), key.c_str()) == 0) return v;
    }
    return fallback;
}

bool applyOption(const std::string &text, const std::string &key, const std::string &value, std::string &out, std::string &error) {
    if (key.empty() || hasBreak(key) || key.find('=') != std::string::npos || hasBreak(value)) { error = "not a usable option"; return false; }
    std::vector<std::string> lines = splitLines(text);
    bool found = false;
    for (std::string &line : lines) {
        std::string k, v;
        if (!splitKeyValue(line, k, v) || found) continue;
        if (strcasecmp(k.c_str(), key.c_str()) != 0) continue;
        const bool crlf = !line.empty() && line.back() == '\r';
        line = k + "=" + value + (crlf ? "\r" : "");
        found = true;
    }
    if (!found) lines.push_back(key + "=" + value);
    out.clear();
    for (const std::string &line : lines) out += line + "\n";
    return true;
}

std::string loadOption(const Paths &paths, const std::string &key, const std::string &fallback) {
    std::string text;
    if (!readText(paths.config, text)) return fallback;
    return optionValue(text, key, fallback);
}

bool saveOption(const Paths &paths, const std::string &key, const std::string &value, std::string &error) {
    std::string text;
    readText(paths.config, text);
    std::string out;
    if (!applyOption(text, key, value, out, error)) return false;
    if (!SafeFileWrite::atomicWrite(paths.config, out)) { error = "the configuration file could not be written"; return false; }
    return true;
}

bool loadCredentials(const Paths &paths, Credentials &out) {
    if (db::Database *d = kept(paths)) {
        Credentials file;
        const bool haveFile = readCredentialFile(paths.config, file);
        if (haveFile && storage::changedByHand(*d, "ra.cfg", credentialsSeen(file))) storeCredentials(*d, file.user, file.password);
        std::map<std::string, std::string> stored;
        if (db::values(*d, db::Store::Secrets, "ra.", stored)) {
            out.user = stored["ra.user"];
            out.password = stored["ra.password"];
            // The file is gone (a new card): the RA Main needs it again.
            std::string error;
            if (!haveFile && !out.user.empty()) writeCredentialFile(paths, out.user, out.password, error);
            return haveFile || !out.user.empty();
        }
    }
    std::string text;
    if (!readText(paths.config, text)) return false;
    out = parseCredentials(text);
    return true;
}

bool saveCredentials(const Paths &paths, const std::string &user, const std::string &password, std::string &error) {
    db::Database *d = kept(paths);
    if (!writeCredentialFile(paths, user, password, error)) return false;
    if (d) {
        Credentials written;
        written.user = user;
        written.password = password;
        storage::changedByHand(*d, "ra.cfg", credentialsSeen(written));
        if (!storeCredentials(*d, user, password)) { error = "the login could not be written to the database"; return false; }
    }
    return true;
}

bool writeCredentialFile(const Paths &paths, const std::string &user, const std::string &password, std::string &error) {
    std::string text;
    readText(paths.config, text);   // a missing file starts empty
    std::string out;
    if (!applyCredentials(text, user, password, out, error)) return false;
    if (!SafeFileWrite::atomicWrite(paths.config, out)) { error = "the configuration file could not be written"; return false; }
    return true;
}

bool keyUsable(const std::string &key) {
    if (key.size() < 8 || key.size() > 64) return false;
    for (char c : key)
        if (!std::isalnum(static_cast<unsigned char>(c))) return false;
    return true;
}

std::string loadApiKey(const Paths &paths) {
    std::string text;
    readText(paths.apiKey, text);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    if (!keyUsable(text)) text.clear();
    if (db::Database *d = kept(paths)) {
        // A key put into the file by hand (tools/ra-set-key.sh) is taken over.
        if (storage::changedByHand(*d, "ra.api_key", text)) db::setValue(*d, db::Store::Secrets, "ra.api_key", text);
        std::map<std::string, std::string> stored;
        if (db::values(*d, db::Store::Secrets, "ra.api_key", stored)) return stored["ra.api_key"];
    }
    return text;
}

bool saveApiKey(const Paths &paths, const std::string &key, std::string &error) {
    if (!key.empty() && !keyUsable(key)) { error = "the key may only have letters and digits"; return false; }
    if (db::Database *d = kept(paths)) {
        loadApiKey(paths);   // a hand edit is taken over first, so it does not undo this one later
        if (!db::setValue(*d, db::Store::Secrets, "ra.api_key", key) || (key.empty() && !db::setProp(*d, "ra", "profile", "summary", std::string()))) {
            error = "the key could not be written to the database";
            return false;
        }
        return true;
    }
    if (key.empty()) {
        unlink(paths.apiKey.c_str());
        unlink(paths.profileCache.c_str());
        return true;
    }
    if (!SafeFileWrite::atomicWrite(paths.apiKey, key + "\n")) { error = "the key file could not be written"; return false; }
    return true;
}

bool loadStamped(const std::string &path, long long &fetchedAt, std::string &text) {
    std::string raw;
    if (!readText(path, raw)) return false;
    const size_t eol = raw.find('\n');
    if (eol == std::string::npos || raw.compare(0, 8, "fetched=") != 0) return false;
    fetchedAt = std::atoll(raw.c_str() + 8);
    text = raw.substr(eol + 1);
    return !text.empty();
}

bool saveStamped(const std::string &path, long long fetchedAt, const std::string &text, std::string &error) {
    if (!SafeFileWrite::atomicWrite(path, "fetched=" + std::to_string(fetchedAt) + "\n" + text)) { error = "the saved answer could not be written"; return false; }
    return true;
}

std::string gameCachePath(const Paths &paths, const std::string &user, long long gameId) {
    std::string safe;
    for (char ch : user) safe += (std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-') ? ch : '_';
    if (safe.empty()) safe = "user";
    return paths.directory + "/games/" + safe + "-" + std::to_string(gameId) + ".json";
}

// game-ids.tsv: "<ROM path>\t<game id>", the newest last.
void rememberGame(const Paths &paths, const std::string &romPath, long long gameId) {
    if (gameId <= 0 || romPath.empty() || romPath.compare(0, 3, "ra:") == 0 || romPath.find_first_of("\t\r\n") != std::string::npos) return;
    const std::string file = paths.directory + "/game-ids.tsv", line = romPath + "\t" + std::to_string(gameId);
    std::vector<std::string> lines;
    std::ifstream in(file);
    for (std::string old; std::getline(in, old);) {
        if (old == line) return;   // known: nothing is written
        if (old.compare(0, romPath.size() + 1, romPath + "\t") != 0) lines.push_back(old);
    }
    lines.push_back(line);
    std::string text;
    for (size_t i = lines.size() > 500 ? lines.size() - 500 : 0; i < lines.size(); ++i) text += lines[i] + "\n";
    SafeFileWrite::atomicWrite(file, text);
}

long long rememberedGame(const Paths &paths, const std::string &path) {
    if (path.empty()) return 0;   // no ROM (a disc or Arcade game): the prefix test below would match every line
    std::ifstream in(paths.directory + "/game-ids.tsv");
    long long found = 0;
    for (std::string line; std::getline(in, line);) {
        const size_t tab = line.rfind('\t');
        if (tab == std::string::npos) continue;
        const std::string rom = line.substr(0, tab);
        // an archived ROM is remembered as "<zip>/<inner>", the library names the zip
        if (rom == path || rom.compare(0, path.size() + 1, path + "/") == 0) found = std::atoll(line.c_str() + tab + 1);
    }
    return found;
}

void pruneGameCache(const Paths &paths, size_t keep) {
    const std::string dir = paths.directory + "/games";
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::pair<long long, std::string>> files;   // modification time, path
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.size() < 6 || name.compare(name.size() - 5, 5, ".json") != 0) continue;
        struct stat info {};
        if (stat((dir + "/" + name).c_str(), &info) == 0 && S_ISREG(info.st_mode)) files.push_back({static_cast<long long>(info.st_mtime), dir + "/" + name});
    }
    closedir(d);
    if (files.size() <= keep) return;
    std::sort(files.begin(), files.end());   // oldest first
    for (size_t i = 0; i + keep < files.size(); ++i) unlink(files[i].second.c_str());
}

bool loadProfileCache(const Paths &paths, long long &fetchedAt, std::string &json) {
    std::string text;
    if (db::Database *d = kept(paths)) text = db::prop(*d, "ra", "profile", "summary");
    else if (!readText(paths.profileCache, text)) return false;
    const size_t eol = text.find('\n');
    if (eol == std::string::npos || text.compare(0, 8, "fetched=") != 0) return false;
    fetchedAt = std::atoll(text.c_str() + 8);
    json = text.substr(eol + 1);
    return !json.empty();
}

bool saveProfileCache(const Paths &paths, long long fetchedAt, const std::string &json, std::string &error) {
    const std::string content = "fetched=" + std::to_string(fetchedAt) + "\n" + json;
    if (db::Database *d = kept(paths))
        if (db::setProp(*d, "ra", "profile", "summary", content)) return true;
    if (!SafeFileWrite::atomicWrite(paths.profileCache, content)) {
        error = "the saved profile could not be written";
        return false;
    }
    return true;
}

AccountRecord parseAccount(const std::string &text) {
    AccountRecord r;
    for (const std::string &line : splitLines(text)) {
        std::string key, value;
        if (!splitKeyValue(line, key, value)) continue;
        if (key == "user") r.user = value;
        else if (key == "score") r.score = std::atoll(value.c_str());
        else if (key == "softcore") r.softcoreScore = std::atoll(value.c_str());
    }
    return r;
}

std::string formatAccount(const AccountRecord &r) {
    std::string out = "user=" + r.user + "\n";
    if (r.score >= 0) out += "score=" + std::to_string(r.score) + "\n";
    if (r.softcoreScore >= 0) out += "softcore=" + std::to_string(r.softcoreScore) + "\n";
    return out;
}

bool loadAccount(const Paths &paths, AccountRecord &out) {
    if (db::Database *d = kept(paths)) {
        std::map<std::string, std::string> stored;
        if (db::values(*d, db::Store::Options, "ra.account.", stored)) {
            std::string text = "user=" + stored["ra.account.user"] + "\n";
            if (stored.count("ra.account.score")) text += "score=" + stored["ra.account.score"] + "\n";
            if (stored.count("ra.account.softcore")) text += "softcore=" + stored["ra.account.softcore"] + "\n";
            out = parseAccount(text);
            return !out.user.empty();
        }
    }
    std::string text;
    if (!readText(paths.account, text)) return false;
    out = parseAccount(text);
    return !out.user.empty();
}

bool saveAccount(const Paths &paths, const AccountRecord &record, std::string &error) {
    if (hasBreak(record.user)) { error = "bad user name"; return false; }
    if (db::Database *d = kept(paths))
        if (storeAccount(*d, record)) return true;
    if (!SafeFileWrite::atomicWrite(paths.account, formatAccount(record))) { error = "the account file could not be written"; return false; }
    return true;
}

void forgetAccount(const Paths &paths) {
    if (db::Database *d = kept(paths)) storeAccount(*d, AccountRecord());
    else unlink(paths.account.c_str());
}

bool inDatabase(const Paths &paths) { return kept(paths) != nullptr; }

std::vector<InstalledCore> parseManifest(const std::string &text) {
    std::vector<InstalledCore> cores;
    for (const std::string &line : splitLines(text)) {
        std::vector<std::string> f;
        std::string field;
        for (char c : line) {
            if (c == '\t') { f.push_back(field); field.clear(); }
            else if (c != '\r') field += c;
        }
        f.push_back(field);
        if (f.size() < 4 || f[0].empty() || f[0][0] == '#') continue;
        InstalledCore core;
        core.name = f[0];
        core.tag = f[1];
        core.sha256 = f[2];
        core.bytes = std::strtoull(f[3].c_str(), nullptr, 10);
        cores.push_back(core);
    }
    return cores;
}

std::string formatManifest(const std::vector<InstalledCore> &cores) {
    std::string out = "# RetroAchievements cores installed by MiSTer Pat's GUI: name, release, sha256, bytes\n";
    for (const InstalledCore &c : cores) out += c.name + "\t" + c.tag + "\t" + c.sha256 + "\t" + std::to_string(c.bytes) + "\n";
    return out;
}

std::vector<InstalledCore> loadManifest(const Paths &paths) {
    std::string text;
    if (!readText(paths.manifest, text)) return {};
    return parseManifest(text);
}

bool saveManifest(const Paths &paths, const std::vector<InstalledCore> &cores, std::string &error) {
    if (!SafeFileWrite::atomicWrite(paths.manifest, formatManifest(cores))) { error = "the list of installed cores could not be written"; return false; }
    return true;
}

}  // namespace RaFiles
