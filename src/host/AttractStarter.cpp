#include "AttractStarter.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "DebugLog.h"
#include "Favorites.h"
#include "Playlists.h"
#include "History.h"
#include "Launcher.h"
#include "GameLibrary.h"
#include "attract/AttractMain.h"
#include "attract/AttractQueue.h"

namespace {

struct Candidate {
    const GameSystem *system = nullptr;
    std::string path;
    std::string name;
};

bool contains(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

}  // namespace

// The first version plays cartridge systems, handhelds and arcade. Not yet: computers (they need a keyboard), disc systems, utilities,
// and the Extra games (some need a disk image selected in the core's menu first).
bool AttractStarter::isEligible(const GameSystem &system) {
    if (!system.launchable() || system.discBased) return false;
    if (system.isArcade) return true;
    return system.group == "Consoles" || system.group == "Handhelds";
}

bool AttractStarter::stopOldHelper() {
    // The helper's lock file holds its pid. Ask it to end and wait a moment; a helper from an older run must not keep rotating.
    const std::string lock = std::string(attract::kWorkDir) + "/lock";
    std::ifstream in(lock);
    long pid = 0;
    if (!(in >> pid) || pid <= 1) return true;
    std::ifstream cmdline("/proc/" + std::to_string(pid) + "/cmdline");
    std::string args((std::istreambuf_iterator<char>(cmdline)), std::istreambuf_iterator<char>());
    if (!contains(args, "--attract")) return true;   // stale pid, not ours
    kill(pid_t(pid), SIGTERM);
    for (int i = 0; i < 20; ++i) {
        if (kill(pid_t(pid), 0) != 0) return true;
        usleep(100000);
    }
    return false;
}

bool AttractStarter::spawnHelper(const std::string &queuePath) {
    char self[1024];
    const ssize_t length = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (length <= 0) { error_ = "cannot find the program to start"; return false; }
    self[length] = '\0';
    // Everything the child needs is prepared before the fork: the GUI has threads, so the child only does async-signal-safe calls.
    std::string queue = queuePath;
    char *const argv[] = {const_cast<char *>("mister-gui"), const_cast<char *>("--attract"), const_cast<char *>(queue.c_str()), nullptr};

    const pid_t first = fork();
    if (first < 0) { error_ = "cannot start the attract mode"; return false; }
    if (first == 0) {
        // A session of its own (no terminal, so the end of the GUI's console cannot hang it up), and a second fork so it can never
        // acquire one. The devices and files the GUI holds must not follow into the helper.
        setsid();
        const pid_t second = fork();
        if (second != 0) _exit(second < 0 ? 1 : 0);
        for (int fd = 3; fd < 256; ++fd) close(fd);
        execv(self, argv);
        _exit(127);
    }
    int status = 0;
    waitpid(first, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) { error_ = "cannot start the attract mode"; return false; }
    return true;
}

bool AttractStarter::start(const Settings &settings) {
    error_.clear();
    std::mt19937 random(std::random_device{}());
    library_.applyCoreAssociations();   // the core each system starts with now (a copied-in DB9 build, RetroAchievements), as for a game started by hand

    // 1. Candidates: where the games come from.
    std::vector<Candidate> pool;
    const auto addStored = [&](const std::string &systemName, const std::string &path, const std::string &name) {
        const GameSystem *system = library_.findSystem(systemName);
        if (!system) system = library_.systemForPath(path);
        if (system && isEligible(*system)) pool.push_back({system, path, name});
    };
    const std::string &source = settings.source;
    if (source == "favorites") {
        for (const FavoriteEntry &entry : favorites_.entries()) addStored(entry.system, entry.path, entry.name);
    } else if (source.compare(0, 9, "playlist:") == 0) {
        // A user playlist (a deleted one has no entries: the empty pool falls back to all games below).
        if (const Playlists::List *list = playlists_.find(source.substr(9)))
            for (const FavoriteEntry &entry : list->entries) addStored(entry.system, entry.path, entry.name);
    } else if (source == "recent") {
        for (const HistoryEntry &entry : history_.entries()) addStored(entry.system, entry.path, entry.name);
    }
    if (pool.empty()) {
        // "All games" and "one system", and the fall-back for a source with nothing in it: one game of every system in turn
        // (so a system with 20 games is shown as often as one with 3000), each game once before any repeats.
        const std::string only = source.compare(0, 7, "system:") == 0 ? source.substr(7) : std::string();
        std::vector<std::vector<Candidate>> perSystem;
        for (const GameSystem &system : library_.systems()) {
            if (!isEligible(system)) continue;
            if (!only.empty() && system.name != only) continue;
            std::vector<std::string> paths = library_.pathsOf(system);
            std::vector<Candidate> list;
            for (const std::string &path : paths) {
                if (contains(path, "/_Extra/")) continue;
                list.push_back({&system, path, std::string()});
            }
            if (list.empty()) continue;
            std::shuffle(list.begin(), list.end(), random);
            perSystem.push_back(std::move(list));
        }
        std::shuffle(perSystem.begin(), perSystem.end(), random);
        // Take from the end of each list (already shuffled), round robin; look at a few more than needed since some files will be gone.
        size_t taken = 0;
        bool any = true;
        while (any && taken < kQueueSize * 2) {
            any = false;
            for (std::vector<Candidate> &list : perSystem) {
                if (list.empty()) continue;
                pool.push_back(std::move(list.back()));
                list.pop_back();
                ++taken;
                any = true;
            }
        }
    } else {
        std::shuffle(pool.begin(), pool.end(), random);
    }

    // 2. Entries: everything the helper needs to start each game, so it needs no library.
    attract::Queue queue;
    std::vector<Candidate> chosen;   // parallel to queue.entries
    std::vector<Game> chosenGames;
    queue.gameTimeSec = settings.gameMinutes * 60;
    queue.confirmOnRight = settings.confirmOnRight;
    for (const Candidate &candidate : pool) {
        if (queue.entries.size() >= kQueueSize) break;
        Game game = GameLibrary::makeStub(*candidate.system, candidate.path);
        if (!candidate.name.empty()) game.name = candidate.name;
        Launcher::Prepared prepared;
        if (!launcher_.prepare(*candidate.system, game, prepared)) continue;   // a file that is gone, a zip without a ROM
        attract::Entry entry;
        entry.name = game.name;
        entry.system = candidate.system->name;
        entry.kind = prepared.isMra ? attract::Entry::Kind::Mra : attract::Entry::Kind::Mgl;
        entry.path = candidate.path;
        entry.value = prepared.value;
        queue.entries.push_back(std::move(entry));
        chosen.push_back(candidate);
        chosenGames.push_back(std::move(game));
    }
    if (queue.entries.empty()) {
        error_ = "no games to show";
        return false;
    }

    // 3. Files in RAM (/tmp), a helper at a time.
    if (!stopOldHelper()) { error_ = "the previous attract mode is still running"; return false; }
    mkdir(attract::kWorkDir, 0700);
    const std::string workDir = attract::kWorkDir;
    const std::string queuePath = workDir + "/" + attract::kQueueName;
    unlink((workDir + "/played").c_str());
    unlink((workDir + "/log").c_str());
    queue.firstLoaded = true;
    if (!attract::writeQueueFile(queuePath, queue)) { error_ = "cannot write " + queuePath; return false; }

    DebugLog::info("attract: " + std::to_string(queue.entries.size()) + " games queued, " + std::to_string(settings.gameMinutes) +
                   " minutes each, source " + source);
    if (!spawnHelper(queuePath)) return false;
    // The first game starts here, like any launch: the GUI then ends with a core already loading and the Main does not bring it back.
    if (!launcher_.launchGame(*chosen[0].system, chosenGames[0])) {
        error_ = launcher_.lastError();
        unlink(queuePath.c_str());   // the helper sees the queue go and ends
        return false;
    }
    return true;
}

void AttractStarter::importPlayed(History &history, const GameLibrary &library) {
    const std::string path = std::string(attract::kWorkDir) + "/played";
    std::ifstream in(path);
    std::string line;
    if (in && std::getline(in, line)) {
        std::vector<std::string> parts;
        std::stringstream split(line);
        std::string part;
        while (std::getline(split, part, '\t')) parts.push_back(part);
        if (parts.size() >= 3 && !parts[2].empty()) {
            const GameSystem *system = library.findSystem(parts[1]);
            if (system) {
                history.remember(system->name, parts[2], parts[0]);
                history.save();
                DebugLog::info("attract: kept " + parts[0] + " (" + parts[1] + ") in the history");
            }
        }
    }
    unlink(path.c_str());
}
