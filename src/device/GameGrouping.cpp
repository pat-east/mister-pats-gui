// Which files make one game in the game list: versions of a title, the disks of a folder, arcade alternatives. Pure: names and paths in,
// games out. The game list shows what this says, and the database stores it (DbImport.cpp), so the two cannot differ.

#include "BaseGameLibrary.h"

#include "GameNames.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <map>
#include <set>

namespace {

using gamenames::arcadeAlternativeTitle;
using gamenames::isMsuName;
using gamenames::lastComponent;
using gamenames::stripTrailingSlash;
using gamenames::trim;
using gamenames::versionKey;
using gamenames::versionTitle;

// What can tell two files apart whose names say the same: 0 the kind of file, 1 the folder, 2 the drive.
std::string distinction(const std::string &path, int how) {
    const std::string clean = stripTrailingSlash(path);
    if (how == 0) {
        const std::string name = lastComponent(clean);
        const size_t dot = name.find_last_of('.');
        std::string kind = dot == std::string::npos ? std::string() : name.substr(dot + 1);
        const bool extension = !kind.empty() && kind.size() <= 4 && std::all_of(kind.begin(), kind.end(), [](unsigned char c) { return std::isalnum(c); }) &&
                               std::any_of(kind.begin(), kind.end(), [](unsigned char c) { return std::isalpha(c); });
        if (!extension) return "Folder";   // a disc game's folder
        for (char &c : kind) c = char(std::toupper(static_cast<unsigned char>(c)));
        return kind;
    }
    if (how == 1) {
        const size_t slash = clean.find_last_of('/');
        return slash == std::string::npos ? std::string() : lastComponent(clean.substr(0, slash));
    }
    if (clean.compare(0, 7, "/media/") != 0) return {};
    return clean.substr(7, clean.find('/', 7) - 7);
}

// Versions with the same label get what tells them apart behind it ("Standard" is replaced by it); numbers where nothing does.
void distinguish(std::vector<Game::Variant> &versions) {
    std::map<std::string, std::vector<size_t>> same;
    for (size_t i = 0; i < versions.size(); ++i) same[versions[i].label].push_back(i);
    for (const auto &entry : same) {
        if (entry.second.size() < 2) continue;
        std::vector<std::string> told(entry.second.size());
        for (int how = 0;; ++how) {
            std::set<std::string> values;
            for (size_t i = 0; i < told.size(); ++i) {
                told[i] = how < 3 ? distinction(versions[entry.second[i]].path, how) : std::to_string(i + 1);
                if (!told[i].empty()) values.insert(told[i]);
            }
            if (values.size() == told.size()) break;
        }
        for (size_t i = 0; i < told.size(); ++i) {
            std::string &label = versions[entry.second[i]].label;
            label = label == "Standard" ? told[i] : label + ", " + told[i];
        }
    }
}

}  // namespace

std::vector<Game> BaseGameLibrary::organizeGames(const GameSystem &system, std::vector<Game> games) {
    if (system.isArcade) {
        std::vector<Game> arcadeGroups;
        std::vector<Game> ordinary;
        std::map<std::string, size_t> groupByTitle;
        std::vector<Game> ungroupedAlternatives;
        for (Game &game : games) {
            const std::string title = arcadeAlternativeTitle(game.path);
            if (title.empty()) { ordinary.push_back(std::move(game)); continue; }
            std::vector<std::string> labels;
            const std::string cleanFilename = versionTitle(game.name, &labels);
            const std::string key = versionKey(title);
            std::string label;
            for (const std::string &part : labels) {
                if (!label.empty()) label += ", ";
                label += part;
            }
            if (label.empty() && cleanFilename.size() > title.size() &&
                versionKey(cleanFilename.substr(0, title.size())) == key)
                label = trim(cleanFilename.substr(title.size()));
            if (label.empty()) label = "Standard";
            game.name = title;
            auto found = groupByTitle.find(key);
            if (found == groupByTitle.end()) {
                groupByTitle[key] = arcadeGroups.size();
                game.versions.push_back({game.path, label});
                arcadeGroups.push_back(std::move(game));
            } else {
                arcadeGroups[found->second].versions.push_back({game.path, label});
            }
        }
        for (Game &game : ordinary) {
            std::vector<std::string> labels;
            const std::string clean = versionTitle(game.name, &labels);
            auto found = groupByTitle.find(versionKey(clean));
            if (found == groupByTitle.end()) {
                ungroupedAlternatives.push_back(std::move(game));
                continue;
            }
            std::string label;
            for (const std::string &part : labels) {
                if (!label.empty()) label += ", ";
                label += part;
            }
            if (label.empty()) label = "Standard";
            arcadeGroups[found->second].versions.push_back({game.path, label});
        }
        for (Game &group : arcadeGroups) {
            if (group.versions.size() <= 1) group.versions.clear();
        }
        games = std::move(arcadeGroups);
        games.insert(games.end(), std::make_move_iterator(ungroupedAlternatives.begin()),
                     std::make_move_iterator(ungroupedAlternatives.end()));
    }

    // A folder below the system's folder that holds the disks (or tapes, or files) of one game is that game, named like the folder: the folder says which files
    // belong together, whatever they are called. It counts when it holds several files and all of them are one title once the tags and the disk are
    // left out. A folder with several titles only sorts: each file stays a game.
    if (!system.isArcade && !system.discBased) {
        std::set<std::string> top;   // the system's folder, also the same folder on another drive (games/C64 on the SD card and on USB)
        for (std::string dir : system.romDirs) { dir = stripTrailingSlash(dir); top.insert(dir); top.insert(lastComponent(dir)); }
        std::map<std::string, std::vector<size_t>> folders;   // folder -> its files in `games`
        for (size_t i = 0; i < games.size(); ++i) {
            if (!games[i].versions.empty() || !gamenames::isDiskImage(games[i].path)) continue;
            const size_t slash = games[i].path.find_last_of('/');
            if (slash == std::string::npos) continue;
            const std::string folder = games[i].path.substr(0, slash);
            if (!top.count(folder) && !top.count(lastComponent(folder))) folders[folder].push_back(i);
        }
        std::set<size_t> merged;
        std::map<size_t, Game> replacement;   // the place of the folder's first file -> the game
        for (const auto &entry : folders) {
            if (entry.second.size() < 2) continue;
            std::set<std::string> titles;
            for (size_t i : entry.second) {
                std::vector<std::string> ignored;
                titles.insert(versionKey(versionTitle(games[i].name, &ignored)));
            }
            if (titles.size() != 1) continue;
            Game folderGame;
            folderGame.name = lastComponent(entry.first);
            std::vector<size_t> order = entry.second;
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return games[a].path < games[b].path; });
            for (size_t i : order) {
                std::vector<std::string> labels;
                versionTitle(games[i].name, &labels);
                std::string label;
                for (const std::string &part : labels) label += (label.empty() ? "" : ", ") + part;
                folderGame.versions.push_back({games[i].path, label.empty() ? "Standard" : label});
            }
            folderGame.path = folderGame.versions.front().path;
            for (size_t i : entry.second) merged.insert(i);
            replacement[order.front()] = std::move(folderGame);
        }
        if (!merged.empty()) {
            std::vector<Game> rebuilt;
            for (size_t i = 0; i < games.size(); ++i) {
                const auto found = replacement.find(i);
                if (found != replacement.end()) { rebuilt.push_back(std::move(found->second)); continue; }
                if (!merged.count(i)) rebuilt.push_back(std::move(games[i]));
            }
            games = std::move(rebuilt);
        }
    }

    // An MSU-1 patch often carries a shorter name than the game ("R-Type III (USA) (MSU1)" for "R-Type III - The Third Lightning (USA)"). When every file
    // of a title is an MSU-1 version and exactly one other title is that name followed by " - ...", the MSU-1 files are versions of that game.
    std::map<std::string, std::string> aliasTitle;   // key of the short title -> the longer game's title
    {
        struct Seen { std::string clean; bool onlyMsu = true; };
        std::map<std::string, Seen> titles;
        for (const Game &game : games) {
            if (!game.versions.empty()) continue;
            std::vector<std::string> labels;
            const std::string clean = versionTitle(game.name, &labels);
            Seen &seen = titles[versionKey(clean)];
            seen.clean = clean;
            if (!isMsuName(game.name)) seen.onlyMsu = false;
        }
        for (const auto &entry : titles) {
            if (!entry.second.onlyMsu) continue;
            const std::string prefix = entry.first + " - ";
            const std::string *target = nullptr;
            int candidates = 0;
            for (auto it = titles.lower_bound(prefix); it != titles.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
                if (it->second.onlyMsu) continue;
                target = &it->second.clean;
                ++candidates;
            }
            if (candidates == 1) aliasTitle[entry.first] = *target;
        }
    }
    const auto canonical = [&](const std::string &clean) {
        const auto found = aliasTitle.find(versionKey(clean));
        return found == aliasTitle.end() ? clean : found->second;
    };

    // Titles whose files make one game: a name with tags says so, and so do several files of the same name.
    std::set<std::string> markedTitles, namedTitles;
    for (const Game &game : games) {
        std::vector<std::string> labels;
        const std::string key = versionKey(canonical(versionTitle(game.name, &labels)));
        if (!labels.empty()) markedTitles.insert(key);
        if (game.versions.empty() && !namedTitles.insert(key).second) markedTitles.insert(key);
    }
    std::map<std::string, size_t> grouped;
    std::vector<Game> organized;
    organized.reserve(games.size());
    for (Game &game : games) {
        if (!game.versions.empty()) {
            organized.push_back(std::move(game));
            continue;
        }
        std::vector<std::string> labels;
        const std::string clean = canonical(versionTitle(game.name, &labels));
        const std::string key = versionKey(clean);
        if (labels.empty() && markedTitles.find(key) == markedTitles.end()) {
            if (game.name != clean) {
                game.name = clean;
            }
            organized.push_back(std::move(game));
            continue;
        }
        game.name = clean;
        std::string label = labels.empty() ? "Standard" : labels.front();
        for (size_t i = 1; i < labels.size(); ++i) label += ", " + labels[i];
        auto found = grouped.find(key);
        if (found == grouped.end()) {
            game.versions.push_back({game.path, label});
            grouped.emplace(key, organized.size());
            organized.push_back(std::move(game));
        } else {
            organized[found->second].versions.push_back({game.path, label});
        }
    }
    for (const auto &entry : grouped) distinguish(organized[entry.second].versions);
    for (Game &game : organized) {
        if (game.versions.size() <= 1) game.versions.clear();
    }
    return organized;
}

std::vector<Game> BaseGameLibrary::applyEntries(const GameSystem &system, std::vector<Game> games, const GameEntries &entries, bool organizeVersions) {
    if (entries.files.empty()) return games;
    const auto entryOf = [&](const std::string &path) {
        const auto found = entries.files.find(path);
        return found == entries.files.end() ? std::string() : found->second;
    };
    const auto infoOf = [&](const std::string &id) -> const GameEntries::Entry * {
        const auto found = entries.entries.find(id);
        return found == entries.entries.end() ? nullptr : &found->second;
    };
    const auto joined = [](const std::vector<std::string> &labels) {
        std::string label;
        for (const std::string &part : labels) label += (label.empty() ? "" : ", ") + part;
        return label;
    };
    // The entry's title and name on a finished game of that entry.
    const auto name = [&](Game &game, const std::string &id) {
        game.entry = id;
        const GameEntries::Entry *info = infoOf(id);
        if (!info) return;
        game.former = info->former;
        game.media = info->media;
        if (info->name.empty()) return;
        if (game.media.empty()) game.media = game.name;
        game.former.push_back(game.name);
        game.name = info->name;
    };

    if (!organizeVersions) {   // every file is its own line: a renamed game's files keep what tells them apart
        for (Game &game : games) {
            const std::string id = entryOf(game.path);
            game.entry = id;
            const GameEntries::Entry *info = infoOf(id);
            if (!info) continue;
            game.former = info->former;
            if (info->name.empty()) continue;
            std::vector<std::string> labels;
            versionTitle(game.name, &labels);
            game.media = game.name;
            game.former.push_back(game.name);
            game.name = info->name;
            if (!labels.empty()) game.name += " (" + joined(labels) + ")";
        }
        return games;
    }

    struct File { std::string path, label; size_t source; };
    std::vector<std::vector<File>> groups;
    std::vector<std::string> ids;
    std::map<std::string, size_t> groupOf;
    std::vector<size_t> sizes(games.size(), 0);   // the files of each game of the name rule
    for (size_t i = 0; i < games.size(); ++i) {
        const Game &game = games[i];
        std::vector<Game::Variant> versions = game.versions;
        if (versions.empty()) versions.push_back({game.path, std::string()});
        sizes[i] = versions.size();
        for (const Game::Variant &version : versions) {
            const std::string id = entryOf(version.path);
            const std::string key = id.empty() ? "\x1f" + std::to_string(i) : id;   // a file the database does not know stays where it is
            const auto found = groupOf.emplace(key, groups.size());
            if (found.second) { groups.push_back({}); ids.push_back(id); }
            groups[found.first->second].push_back({version.path, version.label, i});
        }
    }

    std::vector<Game> out;
    out.reserve(groups.size());
    for (size_t g = 0; g < groups.size(); ++g) {
        const std::vector<File> &files = groups[g];
        const size_t first = files.front().source;
        const bool whole = files.size() == sizes[first] &&
                           std::all_of(files.begin(), files.end(), [first](const File &file) { return file.source == first; });
        if (whole) {   // exactly one game of the name rule
            Game game = std::move(games[first]);
            name(game, ids[g]);
            out.push_back(std::move(game));
            continue;
        }
        const GameEntries::Entry *info = infoOf(ids[g]);
        const std::string title = info ? info->title : std::string();
        // The files whose own title is the entry's lead: the first of them is what the game starts and whose pictures it shows.
        std::vector<std::pair<bool, Game::Variant>> ordered;
        std::string leadName;
        for (const File &file : files) {
            std::vector<std::string> labels;
            const std::string own = gamenames::nameFor(file.path, system.discBased, system.romDirs);
            const bool leads = versionKey(versionTitle(own, &labels)) == versionKey(title);
            std::string label = file.label.empty() ? joined(labels) : file.label;
            if (label.empty()) label = "Standard";
            if (leads && leadName.empty()) leadName = games[file.source].name;
            ordered.push_back({leads, {file.path, label}});
        }
        std::stable_partition(ordered.begin(), ordered.end(), [](const std::pair<bool, Game::Variant> &one) { return one.first; });
        Game game;
        for (auto &one : ordered) game.versions.push_back(std::move(one.second));
        distinguish(game.versions);
        game.path = game.versions.front().path;
        game.name = !title.empty() ? title : games[first].name;
        if (game.versions.size() <= 1) game.versions.clear();
        name(game, ids[g]);
        if (game.media.empty() && !leadName.empty() && leadName != game.name) game.media = leadName;
        out.push_back(std::move(game));
    }
    return out;
}
