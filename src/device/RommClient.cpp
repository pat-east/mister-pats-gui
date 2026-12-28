#include "RommClient.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <poll.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "DebugLog.h"
#include "Downloader.h"
#include "MiniJson.h"
#include "Paths.h"

extern char **environ;

namespace {

// A pipe whose ends are closed on exec and lie above stdin/stdout/stderr (dup2 onto them in the child must not clobber the other end).
bool makePipe(int fds[2]) {
    if (pipe(fds) != 0) return false;
    for (int i = 0; i < 2; ++i) {
        if (fds[i] <= STDERR_FILENO) {
            const int moved = fcntl(fds[i], F_DUPFD, STDERR_FILENO + 1);
            close(fds[i]);
            fds[i] = moved;
        }
        if (fds[i] < 0 || fcntl(fds[i], F_SETFD, FD_CLOEXEC) != 0) {
            if (fds[0] >= 0) close(fds[0]);
            if (fds[1] >= 0) close(fds[1]);
            return false;
        }
    }
    return true;
}

// A value inside double quotes of a curl config file.
std::string quoted(const std::string &value) {
    std::string out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

bool nonEmptyFile(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

std::string readFile(const std::string &path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool validSecret(const std::string &value) {
    for (char c : value)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) return false;
    return value.size() <= 512;
}

}  // namespace

RommClient::RommClient() {
    login_ = RommSettings::load();
    worker_ = std::thread(&RommClient::workerLoop, this);
}

RommClient::~RommClient() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    cancel_.store(true);
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

RommCredentials RommClient::credentials() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return login_;
}

bool RommClient::save(const std::string &field, const std::string &value, std::string &error) {
    error.clear();
    std::string key, stored = value;
    if (field == "url") {
        key = "ROMM_URL";
        if (!RommSettings::normalizeUrl(value, stored, error)) return false;
    } else if (field == "token") {
        key = "ROMM_TOKEN";
        if (!validSecret(value) || value.find(' ') != std::string::npos) { error = "A token has no spaces or control characters."; return false; }
    } else if (field == "user") {
        key = "ROMM_USER";
        if (!validSecret(value) || value.find(':') != std::string::npos) { error = "A user name has no colon or control characters."; return false; }
    } else if (field == "password") {
        key = "ROMM_PASSWORD";
        if (!validSecret(value)) { error = "A password has no control characters."; return false; }
    } else {
        return false;
    }
    if (!RommSettings::save(key, stored)) { error = "The RomM settings file could not be written."; return false; }
    const RommCredentials fresh = RommSettings::load();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        login_ = fresh;
        ++generation_;
        cancel_.store(true);   // a check of the old login is of no use
        if (state_ != CheckState::Checking) state_ = CheckState::NotChecked;
        detail_.clear();
    }
    DebugLog::info("RomM: " + field + (value.empty() ? " removed" : " saved"));   // never the value
    return true;
}

bool RommClient::startCheck() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!login_.configured() || pending_ || state_ == CheckState::Checking) return false;
    state_ = CheckState::Checking;
    detail_.clear();
    cancel_.store(false);
    pending_ = true;
    wake_.notify_one();
    return true;
}

RommClient::CheckState RommClient::checkState() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return login_.configured() ? state_ : CheckState::NotChecked;
}

std::string RommClient::checkStatus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (login_.url.empty()) return "Not configured";
    if (!login_.hasLogin()) return "Needs a token or a login";
    switch (state_) {
        case CheckState::NotChecked: return "Configured";
        case CheckState::Checking: return "Checking\xE2\x80\xA6";
        case CheckState::Ok: return detail_.empty() ? std::string("Connected") : detail_;
        case CheckState::Rejected: return "Login not accepted";
        case CheckState::Unreachable: return "Server not reachable";
        case CheckState::NotRomm: return "No RomM server at this address";
    }
    return "Configured";
}

void RommClient::workerLoop() {
    for (;;) {
        RommCredentials login;
        unsigned generation = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || pending_; });
            if (stopping_) return;
            pending_ = false;
            login = login_;
            generation = generation_;
        }
        const std::string target = std::string(MISTER_PAT_ROOT) + "/romm-check.json";
        CheckState result = CheckState::Unreachable;
        std::string detail, why;
        int status = 0;
        if (get(login, "/api/heartbeat", target, status, 1u << 20, 15, &cancel_, &why)) {
            JsonValue json;
            std::string parseError;
            const std::string version = parseJson(readFile(target), json, parseError) ? json["SYSTEM"]["VERSION"].asString() : std::string();
            if (status != 200 || !json["SYSTEM"].isObject()) {
                result = CheckState::NotRomm;
            } else {
                detail = "RomM" + (version.empty() ? std::string() : " " + version);
                // The login: who it is (me.read), or for a token without that scope whether it may read the platforms.
                if (get(login, "/api/users/me", target, status, 1u << 20, 15, &cancel_, &why) && status == 200) {
                    JsonValue me;
                    const std::string name = parseJson(readFile(target), me, parseError) ? me["username"].asString() : std::string();
                    if (!name.empty()) detail += " \xC2\xB7 " + name;
                    result = CheckState::Ok;
                } else if (status == 401) {
                    result = CheckState::Rejected;
                } else if (status == 403 && get(login, "/api/platforms", target, status, 8u << 20, 20, &cancel_, &why)) {
                    result = status == 200 ? CheckState::Ok : status == 401 || status == 403 ? CheckState::Rejected : CheckState::NotRomm;
                } else {
                    result = status == 0 ? CheckState::Unreachable : CheckState::NotRomm;
                }
            }
        } else if (status != 0) {
            result = CheckState::NotRomm;
        }
        unlink(target.c_str());
        DebugLog::write(result == CheckState::Ok ? DebugLog::Level::Info : DebugLog::Level::Warning,
                        "RomM: check " + std::string(result == CheckState::Ok ? "ok" : result == CheckState::Rejected ? "login rejected"
                                                     : result == CheckState::NotRomm ? "not a RomM answer" : "unreachable") +
                        "; HTTP=" + std::to_string(status) + (why.empty() ? std::string() : "; " + why));
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        if (generation != generation_) {   // the login changed meanwhile: this answer is about the old one
            state_ = CheckState::NotChecked;
            continue;
        }
        state_ = result;
        detail_ = result == CheckState::Ok ? detail : std::string();
    }
}

std::string RommClient::urlFor(const std::string &server, const std::string &pathAndQuery) {
    static const char *hex = "0123456789ABCDEF";
    static const std::string keepAsIs = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~:/?#&=+%";
    std::string out = server;
    for (unsigned char c : pathAndQuery) {
        if (keepAsIs.find(char(c)) != std::string::npos && c != 0) {
            out += char(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}

std::string RommClient::coverUrl(const RommCredentials &login, const std::string &cover, bool &sendLogin) {
    sendLogin = false;
    if (cover.empty()) return std::string();
    if (cover.compare(0, 8, "https://") == 0) return Downloader::safeUrl(cover) ? cover : std::string();
    if (cover.compare(0, 7, "http://") == 0 || login.url.empty()) return std::string();
    sendLogin = true;
    // path_cover_large is "/assets/romm/resources/roms/…/big.png?ts=…" on current servers; older ones sent it without the prefix.
    const std::string path = cover[0] == '/' ? cover : "/assets/romm/resources/" + cover;
    return urlFor(login.url, path);
}

bool RommClient::fetchCover(const RommCredentials &login, const std::string &cover, const std::string &destination, int &httpStatus,
                            std::string *error) {
    httpStatus = 0;
    bool sendLogin = false;
    const std::string url = coverUrl(login, cover, sendLogin);
    if (url.empty()) {
        if (error) *error = "no usable cover address";
        return false;
    }
    if (sendLogin) return get(login, url.substr(login.url.size()), destination, httpStatus, 8u << 20, 30, nullptr, error);
    Downloader downloader;   // the provider's copy (IGDB and the like): no login goes with it
    const bool ok = downloader.fetchWithStatus(url, destination, httpStatus, 30, nullptr, 8u << 20, true);
    if (!ok && error) *error = downloader.lastError();
    return ok && httpStatus == 200;
}

bool RommClient::get(const RommCredentials &login, const std::string &pathAndQuery, const std::string &destination, int &httpStatus,
                     size_t maxBytes, int timeoutSeconds, const std::atomic<bool> *cancel, std::string *error) {
    httpStatus = 0;
    auto fail = [error](const char *why) {
        if (error) *error = why;
        return false;
    };
    if (cancel && cancel->load()) return fail("cancelled");
    if (login.url.empty()) return fail("no server");
    const std::string url = urlFor(login.url, pathAndQuery);
    const bool https = url.compare(0, 8, "https://") == 0;
    if ((!https && url.compare(0, 7, "http://") != 0) || url.size() > 2048 || !Downloader::safeUrl(url) || timeoutSeconds < 1 ||
        maxBytes == 0 || maxBytes > 16u * 1024u * 1024u)
        return fail("refused an unsafe request");
    const std::string certificate = https ? Downloader::certificateFile() : std::string();
    if (https && certificate.empty()) return fail("no certificate bundle on this device");

    std::string config = "url = " + quoted(url) + "\nheader = \"Accept: application/json\"\n";
    if (!login.token.empty()) config += "header = " + quoted("Authorization: Bearer " + login.token) + "\n";
    else if (!login.user.empty()) config += "user = " + quoted(login.user + ":" + login.password) + "\n";

    int configPipe[2] = {-1, -1}, statusPipe[2] = {-1, -1};
    if (!makePipe(configPipe)) return fail("cannot create request pipes");
    if (!makePipe(statusPipe)) {
        close(configPipe[0]);
        close(configPipe[1]);
        return fail("cannot create request pipes");
    }
    unlink(destination.c_str());

    std::vector<std::string> args = {"curl", "-4", "-sS", "--proto", https ? "=https" : "=http,https", "--connect-timeout", "8",
                                     "--max-time", std::to_string(timeoutSeconds), "--max-filesize", std::to_string(maxBytes),
                                     "-w", "%{http_code}", "-o", destination};
    if (https) {
        args.push_back("--cacert");
        args.push_back(certificate);
    }
    args.push_back("--config");
    args.push_back("-");
    std::vector<char *> argv;
    for (std::string &arg : args) argv.push_back(&arg[0]);
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, configPipe[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, statusPipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    pid_t child = -1;
    const int spawned = posix_spawnp(&child, "curl", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(configPipe[0]);
    close(statusPipe[1]);
    if (spawned != 0) {
        close(configPipe[1]);
        close(statusPipe[0]);
        DebugLog::error(std::string("RomM: curl could not start; error=") + std::strerror(spawned));
        return fail("cannot start curl");
    }
    // Hand over the request and close, so curl sees the end of its configuration.
    size_t written = 0;
    while (written < config.size()) {
        const ssize_t n = write(configPipe[1], config.data() + written, config.size() - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += size_t(n);
    }
    std::fill(config.begin(), config.end(), '\0');
    close(configPipe[1]);

    char output[16] = {};
    size_t count = 0;
    bool timedOut = false, cancelled = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds + 5);
    while (count < sizeof(output) - 1) {
        if (cancel && cancel->load()) { cancelled = true; break; }
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if (remaining <= 0) { timedOut = true; break; }
        struct pollfd pfd {statusPipe[0], POLLIN | POLLHUP, 0};
        const int ready = poll(&pfd, 1, int(std::min<long long>(200, remaining)));
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) break;
        if (ready == 0) continue;
        const ssize_t n = read(statusPipe[0], output + count, sizeof(output) - 1 - count);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        count += size_t(n);
    }
    close(statusPipe[0]);
    if (timedOut || cancelled) kill(child, SIGTERM);
    int childStatus = 0;
    while (waitpid(child, &childStatus, 0) < 0 && errno == EINTR) {}
    output[count] = '\0';
    if (count >= 3) httpStatus = std::atoi(output);
    if (cancelled || timedOut || written != config.size()) {
        unlink(destination.c_str());
        httpStatus = 0;
        return fail(cancelled ? "cancelled" : timedOut ? "request timed out" : "request failed");
    }
    if (!WIFEXITED(childStatus) || WEXITSTATUS(childStatus) != 0) {
        unlink(destination.c_str());
        // curl ends with an error for a refused connection, an unknown host or a certificate it does not trust; no HTTP answer then.
        if (httpStatus == 0) return fail("no answer from the server");
        return fail("the answer was not complete");
    }
    if (!nonEmptyFile(destination)) return fail("empty answer");
    return true;
}
