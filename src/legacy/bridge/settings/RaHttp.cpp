#include "bridge/settings/RaHttp.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Downloader.h"

extern char **environ;

namespace RaHttp {

bool escapeForConfig(const std::string &value, std::string &out) {
    out.clear();
    for (char c : value) {
        if (c == '\n' || c == '\r' || c == '\0') return false;
        if (c == '\\' || c == '"') out += '\\';
        out += c;
    }
    return true;
}

RaHttpResult request(const std::string &url, const Fields &fields, const std::vector<std::string> &headers,
                     size_t maxBytes, int timeoutSeconds, const std::atomic<bool> &cancel) {
    RaHttpResult result;
    if (!Downloader::safeUrl(url) || url.compare(0, 8, "https://") != 0) {
        result.error = "unsafe address";
        return result;
    }
    const std::string certificate = Downloader::certificateFile();
    if (certificate.empty()) {
        result.error = "no certificate bundle on this system; nothing was sent";
        return result;
    }

    std::string config = "url = \"" + url + "\"\n";
    for (const std::string &header : headers) {
        std::string escaped;
        if (!escapeForConfig(header, escaped)) { result.error = "bad header"; return result; }
        config += "header = \"" + escaped + "\"\n";
    }
    for (const auto &field : fields) {
        std::string escaped;
        if (!escapeForConfig(field.first + "=" + field.second, escaped)) { result.error = "bad value"; return result; }
        config += "data-urlencode = \"" + escaped + "\"\n";
    }

    int toChild[2], fromChild[2];
    if (pipe(toChild) != 0) { result.error = "pipe failed"; return result; }
    if (pipe(fromChild) != 0) { close(toChild[0]); close(toChild[1]); result.error = "pipe failed"; return result; }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, toChild[0], 0);
    posix_spawn_file_actions_adddup2(&actions, fromChild[1], 1);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&actions, toChild[0]);
    posix_spawn_file_actions_addclose(&actions, toChild[1]);
    posix_spawn_file_actions_addclose(&actions, fromChild[0]);
    posix_spawn_file_actions_addclose(&actions, fromChild[1]);

    std::vector<std::string> args = {"curl", "-sS", "-4", "--proto", "=https", "--proto-redir", "=https", "--max-redirs", "5",
                                     "--cacert", certificate, "--connect-timeout", "12", "-m", std::to_string(timeoutSeconds),
                                     "--max-filesize", std::to_string(maxBytes), "-A", "MiSTerPatsGUI",
                                     "-w", "\n%{http_code}", "-K", "-"};
    std::vector<char *> argv;
    for (std::string &a : args) argv.push_back(&a[0]);
    argv.push_back(nullptr);

    pid_t child = 0;
    const int spawned = posix_spawnp(&child, "curl", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(toChild[0]);
    close(fromChild[1]);
    if (spawned != 0) {
        close(toChild[1]);
        close(fromChild[0]);
        std::fill(config.begin(), config.end(), '\0');
        result.error = "curl could not be started";
        return result;
    }

    signal(SIGPIPE, SIG_IGN);
    size_t written = 0;
    while (written < config.size()) {
        const ssize_t n = write(toChild[1], config.data() + written, config.size() - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += size_t(n);
    }
    close(toChild[1]);
    std::fill(config.begin(), config.end(), '\0');   // the form values (a password) do not outlive the call

    std::string out;
    bool killed = false;
    for (;;) {
        struct pollfd pfd = {fromChild[0], POLLIN, 0};
        const int ready = poll(&pfd, 1, 100);
        if (cancel.load() && !killed) { kill(child, SIGTERM); killed = true; }
        if (ready < 0 && errno != EINTR) break;
        if (ready > 0) {
            char buffer[4096];
            const ssize_t n = read(fromChild[0], buffer, sizeof(buffer));
            if (n <= 0) break;
            out.append(buffer, size_t(n));
            if (out.size() > maxBytes + 64) { kill(child, SIGTERM); killed = true; break; }
        }
    }
    close(fromChild[0]);
    int wait = 0;
    waitpid(child, &wait, 0);

    if (killed) {
        result.cancelled = cancel.load();
        result.error = result.cancelled ? "cancelled" : "the answer is larger than expected";
        return result;
    }
    // The last line is the status code written by -w.
    const size_t cut = out.rfind('\n');
    if (cut != std::string::npos) {
        result.status = std::atoi(out.c_str() + cut + 1);
        out.resize(cut);
    }
    if (result.status == 0) {
        result.error = WIFEXITED(wait) ? "curl exit " + std::to_string(WEXITSTATUS(wait)) : "curl stopped";
        return result;
    }
    result.body = std::move(out);
    return result;
}

}  // namespace RaHttp
