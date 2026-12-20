#pragma once

// A PlaylistStore in memory, with the rules of the device's (names 1 to 32 characters, unique, not a built-in name). For the tests and for the
// development build of the service (host/Main.cpp); the device uses DevicePlaylists.

#include <algorithm>
#include <cctype>

#include "api/PlaylistStore.h"

namespace api {

class MemoryPlaylists : public PlaylistStore {
public:
    struct List { std::string id, name, icon; std::vector<PlaylistEntry> entries; };
    std::vector<PlaylistEntry> favorites, recent;
    std::vector<List> user;
    int failWrites = 0;   // tests: make the next writes fail

    std::vector<PlaylistMeta> lists() override {
        std::vector<PlaylistMeta> out{{"favorites", "Favorites", "star", true, long(favorites.size())}, {"recent", "Recently played", "clock-history", true, long(recent.size())}};
        for (const List &l : user) out.push_back({l.id, l.name, l.icon, false, long(l.entries.size())});
        return out;
    }
    bool entries(const std::string &id, std::vector<PlaylistEntry> &out) override {
        if (id == "favorites") out = favorites;
        else if (id == "recent") out = recent;
        else { const List *l = find(id); if (!l) return false; out = l->entries; }
        return true;
    }
    PlaylistResult create(const std::string &name, const std::string &icon, std::string &idOut) override {
        const PlaylistResult check = checkName(name, std::string());
        if (check != PlaylistResult::Ok) return check;
        if (!icon.empty() && icon.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) return PlaylistResult::BadIcon;
        if (failWrites) return PlaylistResult::WriteFailed;
        idOut = "pl" + std::to_string(100000 + int(user.size()) + 1 + nextId_++);
        user.push_back({idOut, name, icon.empty() ? "images" : icon, {}});
        return PlaylistResult::Ok;
    }
    PlaylistResult update(const std::string &id, const std::string *name, const std::string *icon) override {
        if (id == "favorites" || id == "recent") return PlaylistResult::BuiltIn;
        List *l = find(id);
        if (!l) return PlaylistResult::NotFound;
        if (name) { const PlaylistResult c = checkName(*name, id); if (c != PlaylistResult::Ok) return c; }
        if (icon && icon->find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) return PlaylistResult::BadIcon;
        if (name) l->name = *name;
        if (icon) l->icon = *icon;
        return PlaylistResult::Ok;
    }
    PlaylistResult remove(const std::string &id) override {
        if (id == "favorites" || id == "recent") return PlaylistResult::BuiltIn;
        for (size_t i = 0; i < user.size(); ++i) if (user[i].id == id) { user.erase(user.begin() + long(i)); return PlaylistResult::Ok; }
        return PlaylistResult::NotFound;
    }
    PlaylistResult add(const std::string &id, const PlaylistEntry &entry, bool &wasThere) override {
        wasThere = false;
        if (id == "recent") return PlaylistResult::BuiltIn;
        std::vector<PlaylistEntry> *target = &favorites;
        if (id != "favorites") { List *l = find(id); if (!l) return PlaylistResult::NotFound; target = &l->entries; }
        for (const PlaylistEntry &e : *target) if (e.path == entry.path) { wasThere = true; return PlaylistResult::Ok; }
        if (failWrites) return PlaylistResult::WriteFailed;
        target->push_back(entry);
        return PlaylistResult::Ok;
    }
    PlaylistResult removeGame(const std::string &id, const std::vector<std::string> &paths) override {
        if (id == "recent") return PlaylistResult::BuiltIn;
        std::vector<PlaylistEntry> *target = &favorites;
        if (id != "favorites") { List *l = find(id); if (!l) return PlaylistResult::NotFound; target = &l->entries; }
        target->erase(std::remove_if(target->begin(), target->end(), [&](const PlaylistEntry &e) { return std::find(paths.begin(), paths.end(), e.path) != paths.end(); }), target->end());
        return PlaylistResult::Ok;
    }

    void pathMoved(const std::string &, const std::string &oldPath, const std::string &newPath, const std::string &newName) override {
        auto move = [&](std::vector<PlaylistEntry> &v) { for (PlaylistEntry &e : v) if (e.path == oldPath) { e.path = newPath; e.name = newName; } };
        move(favorites);
        for (List &l : user) move(l.entries);
        recent.erase(std::remove_if(recent.begin(), recent.end(), [&](const PlaylistEntry &e) { return e.path == oldPath; }), recent.end());
    }
    void pathsGone(const std::vector<std::string> &paths) override {
        auto drop = [&](std::vector<PlaylistEntry> &v) { v.erase(std::remove_if(v.begin(), v.end(), [&](const PlaylistEntry &e) { return std::find(paths.begin(), paths.end(), e.path) != paths.end(); }), v.end()); };
        drop(favorites); drop(recent);
        for (List &l : user) drop(l.entries);
    }

private:
    List *find(const std::string &id) { for (List &l : user) if (l.id == id) return &l; return nullptr; }
    PlaylistResult checkName(const std::string &raw, const std::string &ignoreId) {
        std::string name = raw;
        while (!name.empty() && std::isspace(static_cast<unsigned char>(name.front()))) name.erase(name.begin());
        while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.pop_back();
        if (name.empty()) return PlaylistResult::Empty;
        if (name.size() > 32) return PlaylistResult::TooLong;
        auto lower = [](std::string s) { for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; };
        if (lower(name) == "favorites" || lower(name) == "recently played" || lower(name) == "recent") return PlaylistResult::Reserved;
        for (const List &l : user) if (l.id != ignoreId && lower(l.name) == lower(name)) return PlaylistResult::Exists;
        return PlaylistResult::Ok;
    }
    int nextId_ = 0;
};

}  // namespace api
