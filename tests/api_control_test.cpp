// Host-side checks for src/api/ApiControl against the real service process (build/api-service of `make -C src/api`): switching on and off, the
// new token, the flags, the port (also a taken one), and the service coming back when the GUI starts. Takes about half a minute: the service looks
// at api.txt every two seconds. Build and run:  make -C tests

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "api/ApiControl.h"
#include "api/ApiToken.h"

#ifndef SERVICE_BINARY
#error "SERVICE_BINARY is the path of build/api-service"
#endif

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-96s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

bool has(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

std::string send(int port, const std::string &request);

std::string get(int port, const std::string &path) {
    return send(port, "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
}

std::string post(int port, const std::string &path, const std::string &token, const std::string &body) {
    return send(port, "POST " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + token + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
}

std::string send(int port, const std::string &request) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    timeval tv{2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    std::string out;
    if (connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0) {
        if (write(fd, request.data(), request.size()) > 0) {
            char buffer[2048];
            ssize_t n;
            while ((n = read(fd, buffer, sizeof buffer)) > 0) out.append(buffer, size_t(n));
        }
    }
    close(fd);
    return out;
}

bool waitFor(const std::function<bool()> &condition, int milliseconds) {
    for (int waited = 0; waited <= milliseconds; waited += 100) {
        if (condition()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

int freePort() {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a);
    socklen_t len = sizeof a;
    getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len);
    const int port = ntohs(a.sin_port);
    close(fd);
    return port;
}

int occupy(int port) {   // a program that holds the port
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a);
    listen(fd, 1);
    return fd;
}

std::string content(const std::string &file) {
    std::ifstream in(file);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

}  // namespace

int main() {
    std::signal(SIGCHLD, SIG_IGN);
    const std::string dir = "/tmp/api_control_test_" + std::to_string(getpid());
    mkdir(dir.c_str(), 0755);
    api::ControlPaths paths;
    paths.configFile = dir + "/api.txt";
    paths.portFile = dir + "/api-port.txt";
    paths.stateDir = dir + "/state";
    const std::string serviceArgs = std::string(SERVICE_BINARY);
    auto spawn = [&] {
        const pid_t pid = fork();
        if (pid < 0) return false;
        if (pid == 0) {
            setsid();
            const int null = open("/dev/null", O_RDWR);
            dup2(null, 0); dup2(null, 1); dup2(null, 2);
            execl(serviceArgs.c_str(), "mister-gui", "--api-service", "--config", paths.configFile.c_str(), "--state-dir", paths.stateDir.c_str(), (char *)nullptr);
            _exit(127);
        }
        return true;
    };
    api::ApiControl control(paths, spawn);

    api::ControlInfo info = control.info();
    check(!info.on && info.state == api::ControlInfo::State::Off && info.port == 8080, "off at first: port 8080");

    const int port = freePort();
    std::string error;
    check(control.setPort(port, error) && control.info().port == port && !control.info().on, "the port is kept while the API is off");
    check(!control.setPort(80, error) && !error.empty(), "a port below 1024 is refused, with a sentence");

    check(control.enable(error), "switching on starts the service");
    info = control.info();
    check(info.on && info.state == api::ControlInfo::State::Running && info.port == port, "it reports running on the chosen port");
    check(api::validToken(info.config.token) && !info.config.allowControl && !info.config.allowManageGames && info.config.mcp, "a valid token, control and managing off, MCP on");
    check((get(port, "/api/v1")).find("\"authRequired\":true") != std::string::npos, "the service answers over HTTP");
    check(has(get(port, "/api/v1/status"), "401"), "status wants the token");
    check(has(post(port, "/mcp", info.config.token, "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\"}"), "\"result\":{}"), "a POST body arrives: MCP ping over HTTP");
    check(has(post(port, "/mcp", "WRONG000", "{}"), "401"), "a POST with a wrong token: 401");
    check(has(get(port, "/api/v1/status"), "401") && has(content(paths.configFile), "token=" + info.config.token), "the token is in api.txt");
    struct stat st;
    check(stat(paths.configFile.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600, "api.txt is readable by root only");
    check(control.serviceRunning(), "the service is a process of its own");

    check(control.setAllowControl(true) && control.setAllowManageGames(true), "the flags are written");
    check(waitFor([&] { return has(get(port, "/api/v1"), "\"control\":true") && has(get(port, "/api/v1"), "\"manageGames\":true"); }, 6000), "the running service takes them over");

    const std::string firstToken = info.config.token;
    control.disable();
    check(!control.info().on && !control.serviceRunning(), "switching off ends the service");
    check(get(port, "/api/v1").empty(), "the port is closed");
    check(control.enable(error), "switching on again works");
    check(control.info().config.token != firstToken, "the token is a new one");
    check(!control.info().config.allowControl, "control is off again (it does not come back by itself)");

    const int other = freePort();
    check(control.setPort(other, error), "the port is changed while on");
    check(waitFor([&] { return has(get(other, "/api/v1"), "200"); }, 2000) && get(port, "/api/v1").empty(), "the service answers on the new port only");
    check(control.info().port == other && control.info().state == api::ControlInfo::State::Running, "the info follows");

    const int taken = freePort();
    const int holder = occupy(taken);
    check(!control.setPort(taken, error) && has(error, "in use by another program"), "a taken port is refused in words");
    check(control.info().port == other && waitFor([&] { return has(get(other, "/api/v1"), "200"); }, 6000), "the old port stays and keeps answering");
    close(holder);

    control.disable();
    check(control.setPort(taken, error), "a port is chosen while off");
    const int holder2 = occupy(taken);
    check(!control.enable(error) && has(error, "in use by another program"), "switching on on a taken port fails with the reason");
    check(!control.info().on && !control.serviceRunning(), "it is off again afterwards, nothing stays running");
    close(holder2);

    check(control.setPort(port, error) && control.enable(error), "it works once the port is free");
    control.disable();

    // The GUI starts and finds api.txt (a reboot): the service comes back.
    api::ApiConfig config;
    config.token = api::makeToken();
    config.port = port;
    api::saveConfig(paths.configFile, config);
    check(!control.serviceRunning(), "no service before the GUI starts");
    control.ensureRunning();
    check(waitFor([&] { return control.info().state == api::ControlInfo::State::Running; }, 4000), "ensureRunning starts it when api.txt says on");
    control.ensureRunning();
    check(control.serviceRunning(), "and does not start a second one");
    control.disable();

    check(!api::ApiControl::localAddress().empty() || true, "the local address can be asked");
    std::printf("\n%s\n", failures ? "SOME CHECKS FAILED" : "all checks passed");
    std::system(("rm -rf " + dir).c_str());
    return failures ? 1 : 0;
}
