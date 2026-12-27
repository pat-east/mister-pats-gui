#include "api/Backup.h"

#include <cstdio>
#include <set>
#include <sys/stat.h>

namespace api {
namespace {

const char *const kFiles[] = {"favorites.txt", "history.txt", "hidden-systems.txt", "preferences.txt", "systems.conf"};
const char *const kKeyFiles[] = {"thegamesdb-settings.ini", "screenscraper-fr-settings.ini"};

bool regularFile(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool readPipe(const std::string &command, std::string &out) {
    FILE *p = popen(command.c_str(), "r");
    if (!p) return false;
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), p)) > 0) out.append(buffer, n);
    return pclose(p) == 0;
}

}  // namespace

bool backupNameKnown(const std::string &name) {
    for (const char *f : kFiles) if (name == f) return true;
    return backupNameHoldsKeys(name);
}

bool backupNameHoldsKeys(const std::string &name) {
    for (const char *f : kKeyFiles) if (name == f) return true;
    return false;
}

bool backupArchive(const std::string &root, bool includeKeys, std::string &bytes, std::string &error, const std::string &lists) {
    std::string names;
    auto add = [&](const char *f) {
        const std::string &from = !lists.empty() && regularFile(lists + "/" + f) ? lists : root;
        if (regularFile(from + "/" + f)) names += " -C '" + from + "' " + f;
    };
    for (const char *f : kFiles) add(f);
    if (includeKeys) for (const char *f : kKeyFiles) add(f);
    if (names.empty()) { error = "No GUI settings files were found."; return false; }
    bytes.clear();
    if (!readPipe("tar -czf -" + names + " 2>/dev/null", bytes) || bytes.size() < 20) { error = "The settings archive could not be created."; bytes.clear(); return false; }
    return true;
}

bool backupToUsb(const std::string &script, std::string &path, std::string &error, const std::string &lists) {
    std::string out;
    const bool ok = readPipe("'" + script + "'" + (lists.empty() ? std::string() : " '" + lists + "'") + " 2>&1", out);
    const size_t at = out.find("BACKUP_PATH=");
    if (ok && at != std::string::npos) {
        path = out.substr(at + 12);
        while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
        return !path.empty();
    }
    const size_t err = out.find("BACKUP_ERROR=");
    error = err != std::string::npos ? out.substr(err + 13) : "The backup could not be made.";
    while (!error.empty() && (error.back() == '\n' || error.back() == '\r')) error.pop_back();
    return false;
}

std::vector<std::string> backupNames(const std::string &archiveFile) {
    std::string out;
    std::vector<std::string> names;
    if (!readPipe("tar -tzf '" + archiveFile + "' 2>/dev/null", out)) return names;
    std::set<std::string> seen;
    size_t i = 0;
    while (i < out.size()) {
        size_t end = out.find('\n', i);
        if (end == std::string::npos) end = out.size();
        const std::string name = out.substr(i, end - i);
        i = end + 1;
        if (name.empty()) continue;
        if (!backupNameKnown(name) || !seen.insert(name).second) return {};
        names.push_back(name);
    }
    return names;
}

}  // namespace api
