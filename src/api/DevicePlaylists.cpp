#include <algorithm>
#include <strings.h>

#include "api/PlaylistStore.h"
#include "Favorites.h"
#include "History.h"
#include "Playlists.h"

namespace api {
namespace {

PlaylistResult map(Playlists::Result r) {
    switch (r) {
        case Playlists::Result::Ok: case Playlists::Result::Duplicate: return PlaylistResult::Ok;
        case Playlists::Result::Empty: return PlaylistResult::Empty;
        case Playlists::Result::TooLong: return PlaylistResult::TooLong;
        case Playlists::Result::Exists: return PlaylistResult::Exists;
        case Playlists::Result::Reserved: return PlaylistResult::Reserved;
        case Playlists::Result::BadIcon: return PlaylistResult::BadIcon;
        case Playlists::Result::NotFound: return PlaylistResult::NotFound;
        case Playlists::Result::WriteFailed: return PlaylistResult::WriteFailed;
    }
    return PlaylistResult::WriteFailed;
}

bool byTitle(const PlaylistEntry &a, const PlaylistEntry &b) { return strcasecmp(a.name.c_str(), b.name.c_str()) < 0; }

class DevicePlaylists : public PlaylistStore {
public:
    std::vector<PlaylistMeta> lists() override {
        Favorites favorites;
        favorites.load();
        History history;
        history.load();
        Playlists playlists;
        playlists.load();
        std::vector<PlaylistMeta> out;
        out.push_back({"favorites", "Favorites", "star", true, long(favorites.size())});
        out.push_back({"recent", "Recently played", "clock-history", true, long(history.size())});
        for (const Playlists::List &l : playlists.lists()) out.push_back({l.id, l.name, l.icon, false, long(l.entries.size())});
        return out;
    }

    bool entries(const std::string &id, std::vector<PlaylistEntry> &out) override {
        out.clear();
        if (id == "favorites") {
            Favorites favorites;
            favorites.load();
            for (const FavoriteEntry &e : favorites.entries()) out.push_back({e.system, e.path, e.name});
            std::stable_sort(out.begin(), out.end(), byTitle);
            return true;
        }
        if (id == "recent") {
            History history;
            history.load();
            for (const HistoryEntry &e : history.entries()) out.push_back({e.system, e.path, e.name});
            return true;
        }
        Playlists playlists;
        playlists.load();
        const Playlists::List *list = playlists.find(id);
        if (!list) return false;
        for (const FavoriteEntry &e : list->entries) out.push_back({e.system, e.path, e.name});
        std::stable_sort(out.begin(), out.end(), byTitle);
        return true;
    }

    PlaylistResult create(const std::string &name, const std::string &icon, std::string &idOut) override {
        Playlists playlists;
        playlists.load();
        return map(playlists.create(name, icon.empty() ? std::string(Playlists::kDefaultIcon) : icon, idOut));
    }

    PlaylistResult update(const std::string &id, const std::string *name, const std::string *icon) override {
        if (id == "favorites" || id == "recent") return PlaylistResult::BuiltIn;
        Playlists playlists;
        playlists.load();
        if (!playlists.find(id)) return PlaylistResult::NotFound;
        if (name) { const Playlists::Result r = playlists.rename(id, *name); if (r != Playlists::Result::Ok) return map(r); }
        if (icon) { const Playlists::Result r = playlists.setIcon(id, *icon); if (r != Playlists::Result::Ok) return map(r); }
        return PlaylistResult::Ok;
    }

    PlaylistResult remove(const std::string &id) override {
        if (id == "favorites" || id == "recent") return PlaylistResult::BuiltIn;
        Playlists playlists;
        playlists.load();
        return map(playlists.remove(id));
    }

    PlaylistResult add(const std::string &id, const PlaylistEntry &entry, bool &wasThere) override {
        wasThere = false;
        if (id == "recent") return PlaylistResult::BuiltIn;
        if (id == "favorites") {
            Favorites favorites;
            favorites.load();
            if (favorites.contains(entry.path)) { wasThere = true; return PlaylistResult::Ok; }
            favorites.toggle(entry.system, entry.path, entry.name);
            return favorites.save() ? PlaylistResult::Ok : PlaylistResult::WriteFailed;
        }
        Playlists playlists;
        playlists.load();
        if (!playlists.find(id)) return PlaylistResult::NotFound;
        if (playlists.contains(id, entry.path)) { wasThere = true; return PlaylistResult::Ok; }
        return map(playlists.add(id, entry.system, entry.path, entry.name));
    }

    PlaylistResult removeGame(const std::string &id, const std::vector<std::string> &paths) override {
        if (id == "recent") return PlaylistResult::BuiltIn;
        if (id == "favorites") {
            Favorites favorites;
            favorites.load();
            bool changed = false;
            for (const std::string &p : paths) if (favorites.contains(p)) { favorites.toggle(std::string(), p, std::string()); changed = true; }
            if (changed && !favorites.save()) return PlaylistResult::WriteFailed;
            return PlaylistResult::Ok;
        }
        Playlists playlists;
        playlists.load();
        if (!playlists.find(id)) return PlaylistResult::NotFound;
        return map(playlists.removePaths(id, paths));
    }

    void pathMoved(const std::string &system, const std::string &oldPath, const std::string &newPath, const std::string &newName) override {
        Favorites favorites;
        favorites.load();
        if (favorites.contains(oldPath)) {
            favorites.toggle(system, oldPath, std::string());
            favorites.toggle(system, newPath, newName);
            favorites.save();
        }
        History history;
        history.load();
        if (history.forget({oldPath})) history.save();
        Playlists playlists;
        playlists.load();
        for (const std::string &id : playlists.listsContaining(oldPath)) {
            playlists.removePaths(id, {oldPath});
            playlists.add(id, system, newPath, newName);
        }
    }

    void pathsGone(const std::vector<std::string> &paths) override {
        Favorites favorites;
        favorites.load();
        bool changed = false;
        for (const std::string &p : paths) if (favorites.contains(p)) { favorites.toggle(std::string(), p, std::string()); changed = true; }
        if (changed) favorites.save();
        History history;
        history.load();
        if (history.forget(paths)) history.save();
        Playlists playlists;
        playlists.load();
        for (const std::string &p : paths) for (const std::string &id : playlists.listsContaining(p)) playlists.removePaths(id, {p});
    }
};

}  // namespace

std::shared_ptr<PlaylistStore> makePlaylistStore() { return std::make_shared<DevicePlaylists>(); }

}  // namespace api
