#pragma once

#include <map>
#include <string>
#include <vector>

#include "GameLibrary.h"

// The folders a user sorted a system's games into, for the folder row of the Games tab: "Action", "Hacks", "USA". Read from the paths of
// the game list, so nothing is asked of a drive.
//
//   - Only the folder directly in the system's folder counts; what is deeper belongs to it.
//   - A folder that holds one game and is named like it is that game (an unpacked download, a disc), not a folder to choose.
//   - A game with versions in several folders ("USA", "Europe") is in each of them.
//   - Signs in front of a name ("_Japan", "@Mods", "#disk") only sort it and are not shown.
//   - Folders with the same name after that ("#disk" and "disk") are one.
class SubFolders {
public:
    // The key of the games directly in the system's folder.
    static constexpr const char *kLoose = "/";

    struct Folder {
        std::string key;     // the label, or kLoose
        std::string label;   // what is shown ("" for kLoose: the caller names it)
        int games = 0;
    };

    SubFolders() = default;
    SubFolders(const GameSystem &system, const std::vector<Game> &games);

    // The loose games first (in most collections the main ones, the folders hold the rest), then by name.
    // Empty when there is nothing to choose (no folder, or every game in the same one).
    const std::vector<Folder> &list() const { return folders_; }
    bool contains(const std::string &key, const Game &game) const;

private:
    static std::string label(const std::string &folder);
    std::string folderOf(const std::string &path) const;
    std::vector<std::string> foldersOf(const Game &game) const;   // the chosen folders only, no repeats

    std::vector<std::string> dirs_;    // the system's folders, each with a slash at the end
    std::map<std::string, int> counts_;
    std::vector<Folder> folders_;
};
