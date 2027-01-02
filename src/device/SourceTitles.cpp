#include "SourceTitles.h"

#include <dirent.h>

#include <unordered_set>

#include "GameInfoStore.h"
#include "GameNames.h"
#include "GameScreenshotService.h"
#include "LaunchBoxMetadata.h"
#include "SourceOrder.h"

namespace sourcetitles {
namespace {

// The sources above the file name, in order.
std::vector<std::string> above() {
    std::vector<std::string> out;
    for (const std::string &source : sources::order(sources::Kind::Title)) {
        if (source == "file") break;
        out.push_back(source);
    }
    return out;
}

// The stored files, read once per system: a game nobody looked up costs no access to the card.
std::unordered_set<std::string> storedInformation() {
    std::unordered_set<std::string> out;
    if (DIR *dir = opendir(GameInfoStore::directory().c_str())) {
        while (const dirent *entry = readdir(dir)) out.insert(entry->d_name);
        closedir(dir);
    }
    return out;
}

}  // namespace

bool wanted() { return !above().empty(); }

bool apply(const std::string &systemKey, std::vector<Game> &games, bool organizeVersions, const std::function<bool(const Game &)> &named) {
    const std::vector<std::string> order = above();
    if (order.empty() || systemKey.empty()) return false;

    LaunchBoxMetadata::Names launchBox;
    std::unordered_set<std::string> stored;
    for (const std::string &source : order) {
        if (source == "launchbox") launchBox.load(LaunchBoxMetadata::namesFile(LaunchBoxMetadata::kDirectory, systemKey));
        else if (stored.empty()) stored = storedInformation();
    }

    bool changed = false;
    for (Game &game : games) {
        if (named && named(game)) continue;
        std::string title;
        for (const std::string &source : order) {
            if (source == "launchbox") {
                title = launchBox.titleOf(game.name);
            } else {
                const std::string key = gameScreenshotKey(systemKey, game.fileName());
                GameInfoStore::Info info;
                const std::string file = GameInfoStore::pathFor(GameInfoStore::directory(), key);
                if (stored.count(file.substr(file.find_last_of('/') + 1)) &&
                    GameInfoStore::load(GameInfoStore::directory(), key,
                                        source == "thegamesdb" ? GameInfoStore::Source::TheGamesDB : GameInfoStore::Source::ScreenScraper, info))
                    title = info.title;
            }
            if (!title.empty()) break;
        }
        if (title.empty()) continue;

        std::vector<std::string> labels;
        gamenames::versionTitle(game.name, &labels);
        if (!organizeVersions)   // every file is its own line: it keeps what tells it apart
            for (size_t i = 0; i < labels.size(); ++i) title += (i ? ", " : " (") + labels[i] + (i + 1 == labels.size() ? ")" : "");
        if (title == game.name) continue;
        if (game.media.empty()) game.media = game.name;   // screenshots and information stay where they are
        game.former.push_back(game.name);                 // the search still finds it
        game.name = title;
        changed = true;
    }
    return changed;
}

}  // namespace sourcetitles
