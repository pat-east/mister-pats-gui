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

}  // namespace

std::string raCoreFor(const std::string &core) {
    const size_t slash = core.find_last_of('/');
    std::string name = slash == std::string::npos ? core : core.substr(slash + 1);
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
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
    std::string text;
    if (!readText(paths.config, text)) return false;
    out = parseCredentials(text);
    return true;
}

bool saveCredentials(const Paths &paths, const std::string &user, const std::string &password, std::string &error) {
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
    if (!readText(paths.apiKey, text)) return std::string();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return keyUsable(text) ? text : std::string();
}

bool saveApiKey(const Paths &paths, const std::string &key, std::string &error) {
    if (key.empty()) {
        unlink(paths.apiKey.c_str());
        unlink(paths.profileCache.c_str());
        return true;
    }
    if (!keyUsable(key)) { error = "the key may only have letters and digits"; return false; }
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
    if (!readText(paths.profileCache, text)) return false;
    const size_t eol = text.find('\n');
    if (eol == std::string::npos || text.compare(0, 8, "fetched=") != 0) return false;
    fetchedAt = std::atoll(text.c_str() + 8);
    json = text.substr(eol + 1);
    return !json.empty();
}

bool saveProfileCache(const Paths &paths, long long fetchedAt, const std::string &json, std::string &error) {
    if (!SafeFileWrite::atomicWrite(paths.profileCache, "fetched=" + std::to_string(fetchedAt) + "\n" + json)) {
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
    std::string text;
    if (!readText(paths.account, text)) return false;
    out = parseAccount(text);
    return !out.user.empty();
}

bool saveAccount(const Paths &paths, const AccountRecord &record, std::string &error) {
    if (hasBreak(record.user)) { error = "bad user name"; return false; }
    if (!SafeFileWrite::atomicWrite(paths.account, formatAccount(record))) { error = "the account file could not be written"; return false; }
    return true;
}

void forgetAccount(const Paths &paths) { unlink(paths.account.c_str()); }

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
