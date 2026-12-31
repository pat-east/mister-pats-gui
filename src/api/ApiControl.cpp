#include "api/ApiControl.h"
#include "KeptFile.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>

#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "api/ApiToken.h"

namespace api {
namespace {

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::string firstLine(const std::string &file) {
    std::ifstream in(file);
    std::string line;
    if (in) std::getline(in, line);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    return line;
}

bool writeSmallFile(const std::string &file, const std::string &text) {
    const std::string temporary = file + ".new";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    const ssize_t n = write(fd, text.data(), text.size());
    const bool ok = n == ssize_t(text.size()) && fsync(fd) == 0;
    close(fd);
    if (!ok || std::rename(temporary.c_str(), file.c_str()) != 0) { unlink(temporary.c_str()); return false; }
    return true;
}

bool savePort(const std::string &file, const std::string &text) { return keptfile::write(file, text) || writeSmallFile(file, text); }

// Switched off: gone from the database and from the card.
void removeConfig(const std::string &file) {
    keptfile::remove(file);
    unlink(file.c_str());
}

bool isRunningState(const std::string &line, int port) {
    return line == "running " + std::to_string(port);
}

std::string busyText(int port) { return "Port " + std::to_string(port) + " is in use by another program."; }

// What the service says in the state file, as a sentence for the error page.
std::string sentenceFor(const std::string &stateLine, int port) {
    const std::string reason = stateLine.compare(0, 9, "stopped: ") == 0 ? stateLine.substr(9) : stateLine;
    if (reason.compare(0, 5, "Port ") == 0) return busyText(port);
    if (reason.empty()) return "The service did not start.";
    return "The service did not start: " + reason + ".";
}

// The service as a process of its own, detached from the GUI's terminal and session, so it outlives the GUI. The same steps as the attract helper
// (src/host/AttractStarter.cpp): everything the child needs is ready before the fork, because the GUI has threads.
bool spawnSelf() {
    char self[1024];
    const ssize_t length = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (length <= 0) return false;
    self[length] = '\0';
    char *const argv[] = {const_cast<char *>("mister-gui"), const_cast<char *>("--api-service"), nullptr};
    const pid_t first = fork();
    if (first < 0) return false;
    if (first == 0) {
        setsid();
        const pid_t second = fork();
        if (second != 0) _exit(second < 0 ? 1 : 0);
        const int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        for (int fd = 3; fd < 256; ++fd) close(fd);
        execv(self, argv);
        _exit(127);
    }
    int status = 0;
    waitpid(first, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}  // namespace

ApiControl::ApiControl(const ControlPaths &paths, std::function<bool()> spawn) : paths_(paths), spawn_(spawn ? spawn : std::function<bool()>(spawnSelf)) {}

int ApiControl::storedPort() const {
    std::string line, kept;
    bool exists = false;
    if (keptfile::read(paths_.portFile, exists, kept)) line = kept.substr(0, kept.find('\n'));
    else line = firstLine(paths_.portFile);
    const int port = std::atoi(line.c_str());
    return validPort(port) ? port : kDefaultPort;
}

std::string ApiControl::readState() const { return firstLine(paths_.stateDir + "/state"); }

bool ApiControl::serviceRunning() const {
    const long pid = std::atol(firstLine(paths_.stateDir + "/lock").c_str());
    if (pid <= 1) return false;
    struct stat proc;
    if (stat("/proc/self", &proc) != 0) return kill(pid_t(pid), 0) == 0;   // a development machine without /proc
    std::ifstream cmd("/proc/" + std::to_string(pid) + "/cmdline", std::ios::binary);
    std::string args((std::istreambuf_iterator<char>(cmd)), std::istreambuf_iterator<char>());
    return args.find("--api-service") != std::string::npos;   // a stale pid of something else does not count
}

bool ApiControl::stopService(int milliseconds) {
    const long pid = std::atol(firstLine(paths_.stateDir + "/lock").c_str());
    if (!serviceRunning()) return true;
    kill(pid_t(pid), SIGTERM);
    for (int waited = 0; waited < milliseconds; waited += 50) {
        if (!serviceRunning()) return true;
        sleepMs(50);
    }
    return !serviceRunning();
}

bool ApiControl::waitForState(std::string &stateLine, int milliseconds) const {
    for (int waited = 0; waited <= milliseconds; waited += 50) {
        stateLine = readState();
        if (stateLine.compare(0, 8, "running ") == 0 || stateLine.compare(0, 8, "stopped:") == 0) return true;
        sleepMs(50);
    }
    return false;
}

std::string ApiControl::localAddress() {
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) return std::string();
    std::string best;
    int bestRank = 99;
    for (ifaddrs *a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || (a->ifa_flags & IFF_LOOPBACK) || !(a->ifa_flags & IFF_UP)) continue;
        const std::string name = a->ifa_name;
        const int rank = name == "eth0" ? 0 : name == "wlan0" ? 1 : 2;
        char text[INET_ADDRSTRLEN];
        if (rank < bestRank && inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(a->ifa_addr)->sin_addr, text, sizeof text)) {
            best = text;
            bestRank = rank;
        }
    }
    freeifaddrs(list);
    return best;
}

ControlInfo ApiControl::info() const {
    ControlInfo i;
    ApiConfig config;
    i.on = loadConfig(paths_.configFile, config) == LoadResult::Ok;
    i.port = i.on ? config.port : storedPort();
    if (i.on) {
        i.config = config;
        const std::string state = readState();
        if (serviceRunning() && state.compare(0, 8, "running ") == 0) i.state = ControlInfo::State::Running;
        else {
            i.state = ControlInfo::State::Stopped;
            i.stoppedReason = state.compare(0, 9, "stopped: ") == 0 ? state.substr(9) : "not running";
        }
    }
    const std::string ip = localAddress();
    if (!ip.empty()) i.address = "http://" + ip + ":" + std::to_string(i.port);
    return i;
}

bool ApiControl::enable(std::string &error) {
    error.clear();
    stopService(2000);   // one from an earlier run must not answer with its old token
    ApiConfig config;
    config.token = makeToken();
    if (config.token.empty()) { error = "No random numbers are available for the token."; return false; }
    config.port = storedPort();
    if (!saveConfig(paths_.configFile, config)) { error = "The settings file could not be written."; return false; }
    mkdir(paths_.stateDir.c_str(), 0755);
    unlink((paths_.stateDir + "/state").c_str());   // what is read below comes from this start
    if (!spawn_()) { removeConfig(paths_.configFile); error = "The API service could not be started."; return false; }
    std::string state;
    if (!waitForState(state, 4000)) {
        stopService(1000);
        removeConfig(paths_.configFile);
        error = "The API service did not answer in time.";
        return false;
    }
    if (isRunningState(state, config.port)) return true;
    removeConfig(paths_.configFile);
    stopService(1000);
    error = sentenceFor(state, config.port);
    return false;
}

void ApiControl::disable() {
    removeConfig(paths_.configFile);
    stopService(2000);
}

void ApiControl::ensureRunning() {
    ApiConfig config;
    if (loadConfig(paths_.configFile, config) != LoadResult::Ok || serviceRunning()) return;
    unlink((paths_.stateDir + "/state").c_str());
    mkdir(paths_.stateDir.c_str(), 0755);
    spawn_();
}

bool ApiControl::update(const std::function<void(ApiConfig &)> &change) {
    ApiConfig config;
    if (loadConfig(paths_.configFile, config) != LoadResult::Ok) return false;
    change(config);
    return saveConfig(paths_.configFile, config);
}

bool ApiControl::setAllowControl(bool on) { return update([on](ApiConfig &c) { c.allowControl = on; }); }
bool ApiControl::setAllowManageGames(bool on) { return update([on](ApiConfig &c) { c.allowManageGames = on; }); }
bool ApiControl::setMcp(bool on) { return update([on](ApiConfig &c) { c.mcp = on; }); }

bool ApiControl::setPort(int port, std::string &error) {
    error.clear();
    if (!validPort(port)) { error = "The port must be a number from 1024 to 65535."; return false; }
    ApiConfig old;
    const bool on = loadConfig(paths_.configFile, old) == LoadResult::Ok;
    if (!on) {
        if (!savePort(paths_.portFile, std::to_string(port) + "\n")) { error = "The port could not be saved."; return false; }
        return true;
    }
    if (old.port == port) return true;
    ApiConfig moved = old;
    moved.port = port;
    if (!saveConfig(paths_.configFile, moved)) { error = "The settings file could not be written."; return false; }
    std::string state;
    for (int waited = 0; waited <= 8000; waited += 50) {   // the service looks at the file every two seconds
        state = readState();
        if (isRunningState(state, port) || state.compare(0, 8, "stopped:") == 0) break;
        sleepMs(50);
    }
    if (isRunningState(state, port)) {
        savePort(paths_.portFile, std::to_string(port) + "\n");
        return true;
    }
    // It did not move (the port is taken): back to the old one, which has to run again.
    error = state.compare(0, 8, "stopped:") == 0 ? sentenceFor(state, port) : "The API service did not move to the new port in time.";
    saveConfig(paths_.configFile, old);
    stopService(2000);
    unlink((paths_.stateDir + "/state").c_str());
    spawn_();
    return false;
}

}  // namespace api
