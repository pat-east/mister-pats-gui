#include "api/ApiService.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "api/ApiServer.h"
#include "api/Refresh.h"
#include "DebugLog.h"

namespace api {
namespace {

std::atomic<bool> g_stop{false};

void onSignal(int) { g_stop = true; }

void writeState(const std::string &dir, const std::string &line) {
    const std::string path = dir + "/state", temporary = path + ".new";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    const std::string text = line + "\n";
    const ssize_t n = write(fd, text.data(), text.size());
    close(fd);
    if (n != ssize_t(text.size()) || std::rename(temporary.c_str(), path.c_str()) != 0) unlink(temporary.c_str());
}

}  // namespace

void requestStop() { g_stop = true; }

int runService(const ServiceOptions &o) {
    g_stop = false;
    mkdir(o.stateDir.c_str(), 0755);
    const int lock = open((o.stateDir + "/lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) {   // another service holds it
        if (lock >= 0) close(lock);
        return 0;
    }
    if (ftruncate(lock, 0) == 0) {   // the GUI finds the service by this pid (and checks the command line)
        const std::string pid = std::to_string(getpid()) + "\n";
        if (write(lock, pid.data(), pid.size()) < 0) { /* the lock is what counts; the pid is a convenience */ }
    }
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);
    std::signal(SIGHUP, SIG_IGN);    // the GUI's terminal goes away when the GUI exits; the service stays
    std::signal(SIGPIPE, SIG_IGN);   // a client that left in the middle of an answer

    ApiConfig config;
    const LoadResult loaded = loadConfig(o.configFile, config);
    if (loaded == LoadResult::Missing) { writeState(o.stateDir, "off"); close(lock); return 0; }   // the API is off: nothing to serve
    if (loaded == LoadResult::Broken) {
        writeState(o.stateDir, "stopped: api.txt is not valid");
        DebugLog::error("api: api.txt is not valid, the service does not start");
        close(lock);
        return 1;
    }

    ApiSettings settings;
    settings.version = o.version;
    settings.openApi = o.openApi;
    settings.help = o.help;
    settings.achievements = o.achievements;
    settings.onDataChanged = [dir = o.stateDir] { touchRefresh(dir); };
    settings.hostNames = o.hostNames;
    settings.uploadDir = o.uploadDir;
    settings.discCacheDir = o.discCacheDir;
    settings.biosCatalog = o.biosCatalog;
    settings.biosBackupDir = o.biosBackupDir;
    settings.backupRoot = o.backupRoot;
    settings.backupScript = o.backupScript;
    settings.backupLists = o.backupLists;
    settings.stageDir = o.stateDir;
    Api api(settings, o.status, o.library, o.play, o.playlists);
    api.setFacts(o.facts);
    api.setGui(o.gui);
    api.setCuration(o.curation);
    api.setIcons(o.icons);
    if (o.install) api.setInstall(o.install);
    if (o.ini) api.setIni(o.ini);
    if (o.keys) api.setKeys(o.keys);
    api.setConfig(config);

    std::unique_ptr<ApiServer> server;
    std::thread worker;
    auto start = [&](int port, std::string &error) {
        server.reset(new ApiServer(api));
        if (!server->bind(port, error)) { server.reset(); return false; }
        worker = std::thread([&server] { server->serve(); });
        return true;
    };
    auto halt = [&] {
        if (server) server->stop();
        if (worker.joinable()) worker.join();
        server.reset();
    };

    std::string error;
    if (!start(config.port, error)) {
        writeState(o.stateDir, "stopped: Port " + std::to_string(config.port) + " in use");
        DebugLog::warn("api: " + error);
        close(lock);
        return 1;
    }
    writeState(o.stateDir, "running " + std::to_string(config.port));
    DebugLog::info("api: listening on port " + std::to_string(config.port));

    // The event streams: one thread looks at what changed about once a second (and does nothing while no stream is open).
    std::atomic<bool> pollerStop{false};
    std::thread poller([&] {
        while (!pollerStop && !g_stop) {
            api.pollEvents();
            for (int i = 0; i < 10 && !pollerStop && !g_stop; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    auto stopPoller = [&] { pollerStop = true; if (poller.joinable()) poller.join(); };

    int result = 0;
    for (int tick = 0; !g_stop; ++tick) {
        std::this_thread::sleep_for(std::chrono::milliseconds(o.pollMs));
        if (tick % 4 != 3) continue;
        ApiConfig now;
        const LoadResult state = loadConfig(o.configFile, now);
        if (state == LoadResult::Missing) break;   // the user switched the API off
        if (state == LoadResult::Broken || now == config) continue;   // a half-written or unchanged file: keep what runs
        api.setConfig(now);
        if (now.port != config.port) {
            halt();
            if (!start(now.port, error)) {
                writeState(o.stateDir, "stopped: Port " + std::to_string(now.port) + " in use");
                DebugLog::warn("api: " + error);
                result = 1;
                break;
            }
            writeState(o.stateDir, "running " + std::to_string(now.port));
            DebugLog::info("api: now listening on port " + std::to_string(now.port));
        }
        config = now;
    }
    stopPoller();
    halt();
    if (result == 0) writeState(o.stateDir, "off");
    DebugLog::info("api: service ended");
    close(lock);
    return result;
}

}  // namespace api
