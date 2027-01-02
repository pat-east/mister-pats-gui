#include "SubFolders.h"

#include <algorithm>
#include <strings.h>

namespace {

bool startsWith(const std::string &text, const std::string &with) {
    return text.size() >= with.size() && strncasecmp(text.c_str(), with.c_str(), with.size()) == 0;
}

}  // namespace

SubFolders::SubFolders(const GameSystem &system, const std::vector<Game> &games) {
    for (const std::string &dir : system.romDirs) dirs_.push_back(dir + "/");

    std::map<std::string, const Game *> first;
    for (const Game &game : games) {
        std::vector<std::string> seen;
        auto note = [&](const std::string &path) {
            const std::string folder = folderOf(path);
            if (folder.empty() || std::find(seen.begin(), seen.end(), folder) != seen.end()) return;
            seen.push_back(folder);
            ++counts_[folder];
            first.emplace(folder, &game);
        };
        note(game.path);
        for (const Game::Variant &version : game.versions) note(version.path);
    }
    for (auto it = counts_.begin(); it != counts_.end();) {
        const std::string &name = first[it->first]->name;
        if (it->second == 1 && (startsWith(name, it->first) || startsWith(it->first, name))) it = counts_.erase(it);
        else ++it;
    }

    int loose = 0;
    for (const Game &game : games) loose += foldersOf(game).empty() ? 1 : 0;
    for (const auto &entry : counts_) folders_.push_back({entry.first, entry.first, entry.second});
    std::sort(folders_.begin(), folders_.end(), [](const Folder &a, const Folder &b) {
        const int order = strcasecmp(a.label.c_str(), b.label.c_str());
        return order != 0 ? order < 0 : a.key < b.key;
    });
    if (!folders_.empty() && loose > 0) folders_.insert(folders_.begin(), {kLoose, std::string(), loose});
    if (folders_.size() < 2) folders_.clear();
}

std::string SubFolders::folderOf(const std::string &path) const {
    for (const std::string &dir : dirs_) {
        if (path.compare(0, dir.size(), dir) != 0) continue;
        const size_t end = path.find('/', dir.size());
        if (end == std::string::npos) return std::string();
        const std::string folder = path.substr(dir.size(), end - dir.size());
        const bool archive = folder.size() > 4 && strcasecmp(folder.c_str() + folder.size() - 4, ".zip") == 0;   // "<archive>.zip/<game>"
        return archive ? std::string() : label(folder);
    }
    return std::string();
}

std::vector<std::string> SubFolders::foldersOf(const Game &game) const {
    std::vector<std::string> out;
    auto note = [&](const std::string &path) {
        const std::string folder = folderOf(path);
        if (!folder.empty() && counts_.count(folder) && std::find(out.begin(), out.end(), folder) == out.end()) out.push_back(folder);
    };
    note(game.path);
    for (const Game::Variant &version : game.versions) note(version.path);
    return out;
}

bool SubFolders::contains(const std::string &key, const Game &game) const {
    const std::vector<std::string> in = foldersOf(game);
    return key == kLoose ? in.empty() : std::find(in.begin(), in.end(), key) != in.end();
}

std::string SubFolders::label(const std::string &folder) {
    std::string out = folder;
    // Signs in front only sort a folder to the top: "_Japan", "@Mods", "#Aftermarket".
    const size_t name = out.find_first_not_of("_@# ");
    if (name != std::string::npos) out.erase(0, name);
    return out;
}
