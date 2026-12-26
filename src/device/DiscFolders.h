#pragma once

// Which entries of a disc system's folder are games.
//
// On a disc system (PlayStation, Saturn, Mega CD ...) a game is a folder holding a disc image,
// so every folder directly below the system's folder used to be one game. That fails for folders
// that only sort games, such as PSX/NTSC/ and PSX/PAL/ with a folder per game inside: the two
// sorting folders turned into one game each. The rules below tell the two apart:
//
//  - A folder that holds disc images of one title is that game, also when the title has several
//    discs ("Game (Disc 1).cue", "Game (Disc 2).cue").
//  - A folder that holds images of several titles only sorts: each image is a game.
//  - A folder without images, but with folders that hold games, is the game itself when those
//    folders are discs (Game/Disc 1/, Game/Disc 2/), and otherwise only sorts: each folder
//    below it is looked at the same way.
//  - Exactly one folder below it that holds a game is that game (Game/Game/Game.cue, a download
//    unpacked into a folder of the same name).
//
// Folders are followed down to kMaxDepth levels (more when the caller asks for a deeper scan) and no further. The caller passes what counts as
// a disc image and as a folder to skip, so the rules can be checked without the catalogue.

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <functional>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace discfolders {

constexpr unsigned kMaxDepth = 3;

struct Rules {
    std::function<bool(const std::string &fileName)> isImage;         // a disc image by its name
    std::function<bool(const std::string &folderName)> isIgnoredDir;  // a folder never searched
};

inline std::string lower(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The title of a file or folder name without its disc marker: "Game (Disc 2 of 3).cue" and
// "game [disc 1].chd" are both "game"; "Disc 1" is "". A name without a marker comes back as it
// is (in lower case, without the extension when `dropExtension`).
inline std::string trailingDiscTitle(const std::string &name, bool dropExtension) {
    std::string s = lower(name);
    if (dropExtension) {
        const size_t dot = s.find_last_of('.');
        if (dot != std::string::npos && dot > 0 && s.size() - dot <= 5) s.resize(dot);
    }
    const std::string original = s;

    auto trimEnd = [&s]() {
        while (!s.empty() && (s.back() == ' ' || s.back() == '_' || s.back() == '-' || s.back() == '.')) s.pop_back();
    };
    auto digitsEnd = [&s]() {
        size_t i = s.size();
        while (i > 0 && std::isdigit(static_cast<unsigned char>(s[i - 1]))) --i;
        return i;
    };

    if (!s.empty() && (s.back() == ')' || s.back() == ']')) s.pop_back();
    size_t cut = digitsEnd();
    if (cut == s.size()) return original;                    // no number at the end
    s.resize(cut);
    while (!s.empty() && s.back() == ' ') s.pop_back();

    // "disc 1 of 3": the number before "of" is the disc
    if (s.size() >= 2 && s.compare(s.size() - 2, 2, "of") == 0) {
        s.resize(s.size() - 2);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        cut = digitsEnd();
        if (cut == s.size()) return original;
        s.resize(cut);
        while (!s.empty() && s.back() == ' ') s.pop_back();
    }

    // the word in front of the number; it must stand alone, so "abcd 2" is not a disc
    for (const char *word : {"disc", "disk", "cd"}) {
        const std::string w = word;
        if (s.size() < w.size() || s.compare(s.size() - w.size(), w.size(), w) != 0) continue;
        const size_t before = s.size() - w.size();
        if (before > 0 && std::isalnum(static_cast<unsigned char>(s[before - 1]))) continue;
        s.resize(before);
        trimEnd();
        if (!s.empty() && (s.back() == '(' || s.back() == '[')) s.pop_back();
        trimEnd();
        return s;
    }
    return original;
}

// The text of every (...) and [...] group of a name, and the name without them.
inline std::string withoutTags(const std::string &s, std::vector<std::string> *groups = nullptr) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const char open = s[i];
        const char close = open == '(' ? ')' : open == '[' ? ']' : 0;
        const size_t end = close ? s.find(close, i + 1) : std::string::npos;
        if (end == std::string::npos) { out += open; continue; }
        if (groups) groups->push_back(s.substr(i + 1, end - i - 1));
        i = end;
        out += ' ';
    }
    std::string spaced;                                     // one space between words, none at the ends
    for (char c : out) {
        if (c == ' ' && (spaced.empty() || spaced.back() == ' ')) continue;
        spaced += c;
    }
    while (!spaced.empty() && spaced.back() == ' ') spaced.pop_back();
    return spaced;
}

// The title of a file or folder name without its tags and disc marker: "Game (USA) (Disc 2).cue",
// "game [disc 1].chd" and "Game (Rev 1).chd" are all "game"; "Disc 1" is "".
inline std::string discTitle(const std::string &name, bool dropExtension) {
    std::string s = lower(name);
    if (dropExtension) {
        const size_t dot = s.find_last_of('.');
        if (dot != std::string::npos && dot > 0 && s.size() - dot <= 5) s.resize(dot);
    }
    const std::string bare = withoutTags(s);
    return trailingDiscTitle(bare, false);
}

// A folder named like a disc: "Disc 1", "CD2", "Game (Disc 2)".
inline bool looksLikeDisc(const std::string &folderName) {
    const std::string name = lower(folderName);
    if (trailingDiscTitle(name, false) != name) return true;
    std::vector<std::string> groups;
    withoutTags(name, &groups);
    for (const std::string &group : groups)
        if (!group.empty() && trailingDiscTitle(group, false).empty()) return true;
    return false;
}

inline bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

inline void collect(const std::string &path, const Rules &rules, unsigned depth, unsigned maxDepth,
                    std::vector<std::string> &out) {
    DIR *d = opendir(path.c_str());
    if (!d) return;

    std::map<std::string, std::vector<std::string>> titles;   // title -> image files
    std::vector<std::string> folders;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        const std::string full = path + "/" + name;
        if (isDirectory(full)) {
            if (!rules.isIgnoredDir(name)) folders.push_back(full);
        } else if (rules.isImage(name)) {
            titles[discTitle(name, true)].push_back(full);
        }
    }
    closedir(d);

    if (titles.size() == 1) { out.push_back(path); return; }
    if (titles.size() > 1) {
        std::vector<std::string> files;
        for (const auto &title : titles) files.insert(files.end(), title.second.begin(), title.second.end());
        std::sort(files.begin(), files.end());
        out.insert(out.end(), files.begin(), files.end());
        if (depth + 1 < maxDepth)
            for (const std::string &folder : folders) collect(folder, rules, depth + 1, maxDepth, out);
        return;
    }
    if (depth + 1 >= maxDepth) return;

    std::sort(folders.begin(), folders.end());
    std::vector<std::vector<std::string>> found;
    bool allDiscs = true;
    for (const std::string &folder : folders) {
        std::vector<std::string> inner;
        collect(folder, rules, depth + 1, maxDepth, inner);
        if (inner.empty()) continue;
        found.push_back(inner);
        if (!looksLikeDisc(folder.substr(folder.find_last_of('/') + 1))) allDiscs = false;
    }
    if (found.empty()) return;
    if (found.size() > 1 && allDiscs) { out.push_back(path); return; }
    for (const std::vector<std::string> &inner : found) out.insert(out.end(), inner.begin(), inner.end());
}

// The games below `folder`, which sits directly under a disc system's folder.
inline std::vector<std::string> gamesIn(const std::string &folder, const Rules &rules, unsigned maxDepth = kMaxDepth) {
    std::vector<std::string> games;
    collect(folder, rules, 0, std::max(maxDepth, kMaxDepth), games);
    return games;
}

} // namespace discfolders
