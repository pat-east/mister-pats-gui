#pragma once

// What the playlist endpoints need from the device, behind an interface for the tests (docs/API.md). The built-in lists are `favorites` and
// `recent`; the user's lists have the ids the device gives them. The real one is DevicePlaylists (Favorites, History, Playlists of src/device/).

#include <memory>
#include <string>
#include <vector>

namespace api {

struct PlaylistEntry {
    std::string system;   // the system's name
    std::string path;     // the game's file
    std::string name;     // the title kept with the entry
};

struct PlaylistMeta {
    std::string id, name, icon;
    bool builtIn = false;
    long count = 0;
};

enum class PlaylistResult { Ok, Empty, TooLong, Exists, Reserved, BadIcon, NotFound, BuiltIn, WriteFailed };

class PlaylistStore {
public:
    virtual ~PlaylistStore() = default;
    // Favorites, Recently played, then the user's lists by name. Reads the files again on every call.
    virtual std::vector<PlaylistMeta> lists() = 0;
    // The entries as the GUI lists them: Favorites and user lists by title, Recently played newest first. False when there is no such list.
    virtual bool entries(const std::string &id, std::vector<PlaylistEntry> &out) = 0;
    virtual PlaylistResult create(const std::string &name, const std::string &icon, std::string &idOut) = 0;
    virtual PlaylistResult update(const std::string &id, const std::string *name, const std::string *icon) = 0;
    virtual PlaylistResult remove(const std::string &id) = 0;
    // Idempotent. For favorites this marks the game. `paths` are all the files of the game (every version).
    virtual PlaylistResult add(const std::string &id, const PlaylistEntry &entry, bool &wasThere) = 0;
    virtual PlaylistResult removeGame(const std::string &id, const std::vector<std::string> &paths) = 0;
    // A game's file was renamed: favorites and the user's lists keep the entry under the new path; the entry in Recently played is dropped.
    virtual void pathMoved(const std::string &system, const std::string &oldPath, const std::string &newPath, const std::string &newName) { (void)system; (void)oldPath; (void)newPath; (void)newName; }
    // Game files were deleted: every list drops them.
    virtual void pathsGone(const std::vector<std::string> &paths) { (void)paths; }
};

std::shared_ptr<PlaylistStore> makePlaylistStore();

}  // namespace api
