#include "CoreIndex.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <strings.h>
#include <sys/stat.h>
#include <ctime>

namespace {

const char *kCoreDirs[] = {
    "_Console", "_Computer", "_Handheld",   "_Arcade",
    "_Other",   "_Utility",  "_ExtraCores", "_Ports",
};

// The directory a core lives in already states what kind of machine it is.
struct GroupName {
    const char *dir;
    const char *label;
};

const GroupName kGroupNames[] = {
    {"_Console", "Consoles"},   {"_Computer", "Computers"}, {"_Handheld", "Handhelds"},
    {"_Arcade", "Arcade"},      {"_Other", "Other"},        {"_Utility", "Utility"},
    {"_Ports", "Ports"},        {"_ExtraCores", "Other"},
};

bool hasSuffix(const std::string &s, const char *suffix) {
    const size_t n = std::strlen(suffix);
    return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, suffix) == 0;
}


// What a core's file name says. "SNES_20260823.rbf" is the core SNES of that date; "GBA_20261024_512d970_DB9.rbf" is the core GBA
// of that date, built from a commit (512d970) as the variant DB9; "Atari 2600.mgl" has no date. Whatever follows the date and is not a
// commit hash is the variant.
struct CoreFile {
    std::string name, date, variant, stem;
};

bool looksLikeHash(const std::string &s) {
    if (s.size() < 7 || s.size() > 40) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}

CoreFile parseCoreFile(const std::string &filename) {
    CoreFile out;
    const size_t dot = filename.find_last_of('.');
    out.stem = (dot == std::string::npos) ? filename : filename.substr(0, dot);
    out.name = out.stem;

    for (size_t i = 1; i + 9 <= out.stem.size(); ++i) {
        if (out.stem[i] != '_') continue;
        bool allDigits = true;
        for (size_t j = i + 1; j < i + 9; ++j)
            if (out.stem[j] < '0' || out.stem[j] > '9') allDigits = false;
        if (!allDigits || (i + 9 != out.stem.size() && out.stem[i + 9] != '_')) continue;
        out.name = out.stem.substr(0, i);
        out.date = out.stem.substr(i + 1, 8);
        size_t from = i + 10;
        while (from <= out.stem.size()) {
            size_t to = out.stem.find('_', from);
            if (to == std::string::npos) to = out.stem.size();
            const std::string part = out.stem.substr(from, to - from);
            if (!part.empty() && !looksLikeHash(part)) out.variant += (out.variant.empty() ? "" : "_") + part;
            from = to + 1;
        }
        break;
    }
    return out;
}

std::string coreNameOf(const std::string &filename) { return parseCoreFile(filename).name; }

} // namespace

std::string CoreIndex::normalise(const std::string &s) {
    std::string out;
    for (char c : s) {
        if (c >= 'a' && c <= 'z') out.push_back(char(c - 32));
        else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out.push_back(c);
    }
    return out;
}

std::string CoreIndex::groupOf(const std::string &relPath) {
    const size_t slash = relPath.find('/');
    if (slash == std::string::npos) return std::string();

    const std::string dir = relPath.substr(0, slash);
    for (const GroupName &group : kGroupNames)
        if (dir == group.dir) return group.label;

    return std::string();
}

namespace {
// The rbf cores of the given directories (relative to each root), by name without the date, sorted, each once.
std::vector<std::string> rbfNames(const std::vector<std::string> &roots, const std::vector<std::string> &dirs) {
    std::vector<std::string> names;
    for (const std::string &root : roots) {
        for (const std::string &dirName : dirs) {
            DIR *d = opendir((root + "/" + dirName).c_str());
            if (!d) continue;
            while (dirent *entry = readdir(d)) {
                const std::string filename = entry->d_name;
                if (filename.empty() || filename[0] == '.' || !hasSuffix(filename, ".rbf")) continue;   // .mgl files only point at an rbf
                const std::string name = coreNameOf(filename);
                if (name.empty() || name.find(']') != std::string::npos) continue;
                bool seen = false;
                for (const std::string &n : names) seen = seen || strcasecmp(n.c_str(), name.c_str()) == 0;
                if (!seen) names.push_back(name);
            }
            closedir(d);
        }
    }
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
    return names;
}
}  // namespace

std::vector<std::string> CoreIndex::coreNames(const std::vector<std::string> &roots) {
    std::vector<std::string> dirs;
    for (const char *dirName : kCoreDirs)
        if (std::strcmp(dirName, "_Arcade") != 0 && std::strcmp(dirName, "_Utility") != 0) dirs.push_back(dirName);
    return rbfNames(roots, dirs);
}

void CoreIndex::scan(const std::vector<std::string> &roots) {
    cores_.clear();

    for (const std::string &root : roots) {
        for (const char *name : kCoreDirs) {
            const std::string dir = root + "/" + name;
            DIR *d = opendir(dir.c_str());
            if (!d) continue;

            while (dirent *entry = readdir(d)) {
                const std::string filename = entry->d_name;
                if (filename.empty() || filename[0] == '.') continue;
                if (!hasSuffix(filename, ".rbf") && !hasSuffix(filename, ".mgl")) continue;

                const CoreFile file = parseCoreFile(filename);
                Entry core;
                core.key = normalise(file.name);
                core.relPath = std::string(name) + "/" + file.name;
                core.dir = name;
                core.name = file.name;
                core.variant = file.variant;
                core.date = file.date;
                core.shortcut = !hasSuffix(filename, ".rbf");
                core.stem = core.shortcut ? file.name : file.stem;
                core.group = groupOf(core.relPath);
                if (!core.key.empty()) cores_.push_back(core);
            }
            closedir(d);
        }
    }

    // The cores of RetroAchievements: undated files, in a folder of ours. Each is the variant "RetroAchievements" of its name, so a system can be
    // given one by hand; the date of the file stands for its version.
    for (const std::string &root : roots) {
        const std::string dir = std::string(retroAchievementsDirectory());
        DIR *d = opendir((root + "/" + dir).c_str());
        if (!d) continue;
        while (dirent *entry = readdir(d)) {
            const std::string filename = entry->d_name;
            if (filename.empty() || filename[0] == '.' || !hasSuffix(filename, ".rbf")) continue;
            const CoreFile file = parseCoreFile(filename);
            Entry core;
            core.key = normalise(file.name);
            core.relPath = dir + "/" + file.name;
            core.dir = dir;
            core.name = file.name;
            core.variant = "RetroAchievements";
            core.stem = file.stem;
            core.group = "RetroAchievements";
            core.manual = true;
            struct stat info {};
            if (!core.key.empty() && stat((root + "/" + dir + "/" + filename).c_str(), &info) == 0) {
                char date[16] = {};
                const time_t when = info.st_mtime;
                struct tm local {};
                if (localtime_r(&when, &local)) std::strftime(date, sizeof(date), "%Y%m%d", &local);
                core.date = date;
                cores_.push_back(core);
            }
        }
        closedir(d);
    }

    // The preferred build of a name comes first, so the first match is the one to use: the plain core before its variants, then the newest.
    std::stable_sort(cores_.begin(), cores_.end(), [](const Entry &a, const Entry &b) {
        if (a.key != b.key) return a.key < b.key;
        if (a.dir != b.dir) return a.dir < b.dir;
        if (a.variant.empty() != b.variant.empty()) return a.variant.empty();
        if (a.variant != b.variant) return a.variant < b.variant;
        return a.date > b.date;
    });
}

std::string CoreIndex::labelOf(const std::string &name, const std::string &variant) {
    return variant.empty() ? name : name + " (" + variant + ")";
}

namespace {
// The text between "<tag ...>" and "</tag>", and the whole element as it stands (attributes kept, as Main reads them).
bool xmlElement(const std::string &xml, const std::string &tag, std::string &content, std::string &element) {
    const std::string open = "<" + tag;
    size_t at = 0;
    for (;;) {
        at = xml.find(open, at);
        if (at == std::string::npos) return false;
        const char next = at + open.size() < xml.size() ? xml[at + open.size()] : '\0';
        if (next == '>' || next == ' ' || next == '\t' || next == '\n' || next == '\r') break;
        at += open.size();
    }
    const size_t head = xml.find('>', at);
    const size_t close = xml.find("</" + tag + ">", at);
    if (head == std::string::npos || close == std::string::npos || close < head) return false;
    content = xml.substr(head + 1, close - head - 1);
    element = xml.substr(at, close + tag.size() + 3 - at);
    return true;
}
}  // namespace

std::string CoreIndex::shortcutLines(const std::string &core, const std::vector<std::string> &roots) {
    if (core.empty() || core.find("..") != std::string::npos) return std::string();
    for (const std::string &root : roots) {
        std::ifstream in(root + "/" + core + ".mgl", std::ios::binary);
        if (!in) continue;
        std::string xml((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (xml.size() > 64 * 1024) continue;
        std::string content, element;
        if (!xmlElement(xml, "rbf", content, element) || content.empty()) continue;
        std::string lines = "\t" + element + "\n";
        std::string setContent, setElement;
        if (xmlElement(xml, "setname", setContent, setElement)) lines += "\t" + setElement + "\n";
        return lines;
    }
    return std::string();
}

std::string CoreIndex::pathOf(const Entry &entry) const {
    // Main finds a core by the name alone in the folder: the greatest file name that starts with the name and goes on with "." or "_" wins
    // (mra_loader.cpp, get_rbf). That is this entry only when no other variant of the name is there and no longer name that begins the same
    // way sorts after it ("GBA_accuracy_..." beats "GBA_2026..."); otherwise the MGL has to name the file.
    const std::string mine = entry.stem + ".rbf";
    const size_t length = entry.name.size();
    for (const Entry &other : cores_) {
        if (&other == &entry || other.dir != entry.dir || other.shortcut) continue;
        if (other.key == entry.key && other.variant != entry.variant) return entry.dir + "/" + entry.stem;
        const std::string file = other.stem + ".rbf";
        if (file.size() <= length || strncasecmp(file.c_str(), entry.name.c_str(), length) != 0) continue;
        if (file[length] != '.' && file[length] != '_') continue;
        if (file > mine) return entry.dir + "/" + entry.stem;
    }
    return entry.relPath;
}

std::vector<CoreIndex::Build> CoreIndex::builds() const {
    std::vector<Build> out;
    for (const Entry &entry : cores_) {
        const std::string id = entry.dir + "/" + labelOf(entry.name, entry.variant);
        bool seen = false;
        for (const Build &build : out) seen = seen || build.id == id;
        if (seen) continue;   // cores_ lists the newest build of a variant first
        Build build;
        build.name = entry.name;
        build.variant = entry.variant;
        build.label = labelOf(entry.name, entry.variant);
        build.date = entry.date;
        build.id = id;
        build.path = pathOf(entry);
        build.group = entry.group;
        out.push_back(build);
    }
    std::sort(out.begin(), out.end(), [](const Build &a, const Build &b) {
        const int c = strcasecmp(a.label.c_str(), b.label.c_str());
        return c != 0 ? c < 0 : a.id < b.id;
    });
    return out;
}

const CoreIndex::Build *CoreIndex::buildById(const std::vector<Build> &builds, const std::string &id) const {
    for (const Build &build : builds)
        if (build.id == id) return &build;
    return nullptr;
}

std::string CoreIndex::find(const std::vector<std::string> &names) const {
    for (const std::string &name : names) {
        const std::string key = normalise(name);
        if (key.empty()) continue;
        for (const Entry &core : cores_)
            if (!core.manual && core.key == key) return pathOf(core);
    }

    // Only then loosen up. Doing this in a second pass matters: an exact match anywhere in
    // the list must beat a prefix match on an earlier name. Among several prefix matches the
    // closest in length wins, so "Minimig" beats "MinimigUSERIO2" and "GBA" beats "GBA2P".
    for (const std::string &name : names) {
        const std::string key = normalise(name);
        if (key.size() < 3) continue;
        const Entry *best = nullptr;
        size_t bestGap = 0;
        for (const Entry &core : cores_) {
            if (core.key.empty() || core.manual) continue;
            if (core.key.compare(0, key.size(), key) != 0 && key.compare(0, core.key.size(), core.key) != 0) continue;
            const size_t gap = core.key.size() > key.size() ? core.key.size() - key.size() : key.size() - core.key.size();
            if (!best || gap < bestGap) { best = &core; bestGap = gap; }
        }
        if (best) return pathOf(*best);
    }

    return std::string();
}
