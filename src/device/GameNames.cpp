#include "GameNames.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <strings.h>
#include <cstdint>
#include <cstdio>
#include <string>

// Declared in GameScreenshotService.h.
std::string gameScreenshotKey(const std::string &system, const std::string &title) {
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char ch : system + ":" + title) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    char value[19];
    std::snprintf(value, sizeof(value), "g-%016llx", static_cast<unsigned long long>(hash));
    return value;
}

namespace gamenames {

std::string stripTrailingSlash(const std::string &path) {
    if (path.size() > 1 && path.back() == '/') return path.substr(0, path.size() - 1);
    return path;
}

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string lastComponent(const std::string &path) {
    const std::string clean = stripTrailingSlash(path);
    const size_t slash = clean.find_last_of('/');
    return (slash == std::string::npos) ? clean : clean.substr(slash + 1);
}

// The extensions that make a single file a disc image rather than a folder of tracks.
bool isDiscExtension(std::string ext) {
    for (char &c : ext)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return ext == "cue" || ext == "chd" || ext == "iso" || ext == "ccd";
}

// A folder named after a region: "PAL", "NTSC-J", "Europe". Kept in one place, so a disc game filed as
// Game/PAL/ and Game/NTSC/ is told from a game that happens to be called "PAL".
bool isRegionFolderName(const std::string &name) {
    static const char *const kRegions[] = {
        "pal", "ntsc", "ntsc-u", "ntsc-us", "ntsc-j", "ntsc-jp", "ntsc-c", "ntsc-k",
        "usa", "us", "europe", "eu", "japan", "jp", "world", "korea", "asia", "australia", "brazil",
    };
    for (const char *region : kRegions)
        if (strcasecmp(name.c_str(), region) == 0) return true;
    return false;
}

// Region, revision and language tags live at the end of ROM filenames. Remove all
// consecutive trailing parenthetical tags for the browser title while retaining the
// original path and each tag as the launch choice.
// TOSEC names put the year and the publisher in two groups right behind the title: "Alter Ego Female (1985)(Activision)(Disk 1 of 3 Side A)[Up]".
// Both are cut out (with the groups glued together, there is no space between them), so the title and what tells the files apart are left.
std::string withoutYearAndPublisher(const std::string &name, bool &found) {
    found = false;
    for (size_t at = name.find('('); at != std::string::npos; at = name.find('(', at + 1)) {
        const size_t close = name.find(')', at);
        if (close == std::string::npos) break;
        const std::string year = name.substr(at + 1, close - at - 1);
        const bool isYear = year.size() >= 4 && (year.compare(0, 2, "19") == 0 || year.compare(0, 2, "20") == 0) &&
            std::all_of(year.begin() + 2, year.begin() + 4, [](unsigned char c) { return std::isdigit(c) || c == 'x' || c == 'X' || c == '?'; }) &&
            (year.size() == 4 || year[4] == '-');
        if (!isYear || at == 0 || name[at - 1] != ' ' || close + 1 >= name.size() || name[close + 1] != '(') continue;
        const size_t end = name.find(')', close + 2);
        if (end == std::string::npos) break;
        found = true;
        return trim(name.substr(0, at)) + (end + 1 < name.size() && name[end + 1] == '(' ? " " : "") + name.substr(end + 1);
    }
    return name;
}

std::string versionTitle(const std::string &name, std::vector<std::string> *labels) {
    bool tosec = false;   // the name has the TOSEC year and publisher: its [...] tags are dump tags, whatever stands in front of them
    std::string title = withoutYearAndPublisher(name, tosec);
    // GoodTools-style names commonly end in a mixture such as "(USA) [!]". Strip one
    // recognized suffix at a time from the right so the region tag is reached after the
    // trailing dump tag, regardless of their order or count.
    while (!title.empty()) {
        if (title.back() == ')') {
            const size_t open = title.find_last_of('(');
            if (open == std::string::npos || open == 0 ||
                (title[open - 1] != ' ' && title[open - 1] != ')'))
                break;
            std::string label = trim(title.substr(open + 1, title.size() - open - 2));
            if (label.empty()) break;
            labels->insert(labels->begin(), label);
            title.erase(title[open - 1] == ')' ? open : open - 1);
            continue;
        }
        if (title.back() == ']') {
            const size_t open = title.find_last_of('[');
            if (open == std::string::npos || open == 0) break;
            const std::string tag = title.substr(open + 1, title.size() - open - 2);
            if (tosec || title[open - 1] == ')' || title[open - 1] == ']') {
                // A TOSEC dump tag glued to the group before it ("(Side A)[cr BB]", "[Up]"): not part of the title. A save disk is a version of its own.
                std::string lower = tag;
                for (char &c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
                if (lower.compare(0, 4, "save") == 0) labels->insert(labels->begin(), "Save disk");
                title.erase(open);
                while (!title.empty() && title.back() == ' ') title.pop_back();
                continue;
            }
            if (title[open - 1] != ' ') break;
            const bool numericRomTag = tag.size() == 4 &&
                std::all_of(tag.begin(), tag.end(), [](unsigned char c) { return std::isdigit(c); });
            const bool dumpTag = tag == "!" || numericRomTag || (!tag.empty() &&
                ((tag[0] == 'a' || tag[0] == 'b' || tag[0] == 'o' || tag[0] == 'p' ||
                  tag[0] == 'h' || tag[0] == 't' || tag[0] == 'u' || tag[0] == 'v') &&
                 tag.size() > 1 && std::isdigit(static_cast<unsigned char>(tag[1]))));
            if (!dumpTag) break;
            if (numericRomTag) labels->insert(labels->begin(), tag);
            title.erase(open - 1);
            continue;
        }
        break;
    }
    return trim(title);
}

std::string versionKey(const std::string &title) {
    std::string key;
    bool space = false;
    for (unsigned char c : title) {
        if (c == ' ' || c == '\t') { space = !key.empty(); continue; }
        if (space) key.push_back(' ');
        space = false;
        key.push_back(char(std::tolower(c)));
    }
    return key;
}

std::string arcadeAlternativeTitle(const std::string &path) {
    const std::string marker = "_alternatives/_";
    const size_t at = path.find(marker);
    if (at == std::string::npos) return {};
    const size_t start = at + marker.size();
    const size_t end = path.find('/', start);
    if (end == std::string::npos) return {};
    std::string title = path.substr(start, end - start);
    std::replace(title.begin(), title.end(), '_', ' ');
    return trim(title);
}

std::string nameFor(const std::string &path, bool discBased, const std::vector<std::string> &systemDirs) {
    const std::string filename = lastComponent(path);

    // Game/PAL/ and Game/NTSC/ on a disc system: the game is the folder above, the region is a
    // version of it. Named "Game (PAL)", the grouping of versions makes one game of them. A region
    // folder straight in the system folder (PSX/PAL/) is a place to sort games, not part of a name.
    if (discBased && isRegionFolderName(filename)) {
        std::string parent = path.substr(0, path.size() - filename.size());
        while (parent.size() > 1 && parent.back() == '/') parent.pop_back();
        bool inSystemFolder = false;
        for (std::string dir : systemDirs) {
            while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
            if (dir == parent) inSystemFolder = true;
        }
        const std::string game = lastComponent(parent);
        if (!inSystemFolder && !game.empty() && !isRegionFolderName(game)) return game + " (" + filename + ")";
    }

    // Cut off the extension — but on a disc system the entry is normally a folder, and
    // folder names carry dots as readily as any title does: "Capcom vs. SNK - Millennium
    // Fight 2000 Pro", "Bio F.R.E.A.K.S", "A.IV - Evolution Global". Cutting at the last dot
    // there leaves "Capcom vs" and, worse, looks for artwork under that name too.
    const size_t dot = filename.find_last_of('.');
    if (dot != std::string::npos && dot > 0) {
        const std::string extension = filename.substr(dot + 1);
        if (!discBased || isDiscExtension(extension)) return filename.substr(0, dot);
    }
    return filename;
}

std::string regionsOf(const std::vector<std::string> &labels) {
    static const char *const kNames[][2] = {
        {"usa", "us"}, {"u", "us"}, {"ntsc-u", "us"}, {"europe", "eu"}, {"e", "eu"}, {"pal", "eu"}, {"japan", "jp"}, {"j", "jp"}, {"ntsc-j", "jp"},
        {"world", "wor"}, {"w", "wor"}, {"france", "fr"}, {"germany", "de"}, {"spain", "es"}, {"italy", "it"}, {"united kingdom", "uk"}, {"uk", "uk"},
        {"australia", "au"}, {"brazil", "br"}, {"korea", "kr"}, {"china", "cn"}, {"asia", "asi"}, {"canada", "ca"}, {"netherlands", "nl"}, {"sweden", "se"},
    };
    std::vector<std::string> found;
    for (const std::string &label : labels) {
        for (size_t at = 0, end; at <= label.size(); at = end + 1) {   // "(USA, Europe)"
            end = label.find(',', at);
            if (end == std::string::npos) end = label.size();
            std::string part = trim(label.substr(at, end - at));
            for (char &c : part) c = char(std::tolower(static_cast<unsigned char>(c)));
            for (const auto &name : kNames)
                if (part == name[0] && std::find(found.begin(), found.end(), name[1]) == found.end()) found.push_back(name[1]);
        }
    }
    std::string out;
    for (const std::string &code : found) out += (out.empty() ? "" : ",") + code;
    return out;
}

}  // namespace gamenames
