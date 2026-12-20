#include "api/GuiCall.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>
#include <thread>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace api {
namespace {

const char *kCall = "gui-call-";
const char *kReply = "gui-reply-";

bool safeId(const std::string &id) {
    if (id.empty() || id.size() > 40) return false;
    for (char c : id) if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-')) return false;
    return true;
}

std::string oneLine(std::string text) {
    for (char &c : text) if (c == '\n' || c == '\r') c = ' ';
    return text;
}

// 0600: a call may carry a key or a password on its way to the GUI (it is removed as soon as the GUI has taken it).
bool writeAtomically(const std::string &path, const std::string &text) {
    const std::string temporary = path + ".new";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const ssize_t n = write(fd, text.data(), text.size());
    close(fd);
    if (n != ssize_t(text.size()) || std::rename(temporary.c_str(), path.c_str()) != 0) { unlink(temporary.c_str()); return false; }
    return true;
}

bool readAll(const std::string &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream all;
    all << in.rdbuf();
    out = all.str();
    return true;
}

bool endsWith(const std::string &s, const std::string &tail) { return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0; }

class FileGuiLink : public GuiLink {
public:
    explicit FileGuiLink(std::string dir) : dir_(std::move(dir)) {}
    bool call(const std::string &op, const std::string &argsJson, int timeoutMs, int &status, std::string &body) override {
        GuiCallRequest request;
        request.id = std::to_string(long(getpid())) + "-" + std::to_string(++counter_) + "-" + std::to_string(long(std::time(nullptr)));
        request.op = op;
        request.args = argsJson;
        request.time = long(std::time(nullptr));
        if (!postGuiCall(dir_, request)) return false;
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < end) {
            if (takeGuiReply(dir_, request.id, status, body)) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        withdrawGuiCall(dir_, request.id);
        return takeGuiReply(dir_, request.id, status, body);   // it may have come in the last moment
    }
private:
    std::string dir_;
    std::atomic<unsigned> counter_{0};
};

}  // namespace

bool postGuiCall(const std::string &dir, const GuiCallRequest &r) {
    if (!safeId(r.id)) return false;
    mkdir(dir.c_str(), 0755);
    return writeAtomically(dir + "/" + kCall + r.id, oneLine(r.op) + "\n" + std::to_string(r.time) + "\n" + oneLine(r.args));
}

std::vector<GuiCallRequest> takeGuiCalls(const std::string &dir, long maxAgeSeconds) {
    std::vector<GuiCallRequest> out;
    DIR *d = opendir(dir.c_str());
    if (!d) return out;
    std::vector<std::string> names;
    while (const dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.compare(0, 9, kCall) == 0 && !endsWith(name, ".new")) names.push_back(name);
    }
    closedir(d);
    const long now = long(std::time(nullptr));
    for (const std::string &name : names) {
        const std::string path = dir + "/" + name;
        std::string text;
        const bool read = readAll(path, text);
        unlink(path.c_str());   // taken: never answered twice
        if (!read) continue;
        GuiCallRequest r;
        r.id = name.substr(9);
        const size_t a = text.find('\n'), b = a == std::string::npos ? a : text.find('\n', a + 1);
        if (b == std::string::npos || !safeId(r.id)) continue;
        r.op = text.substr(0, a);
        r.time = std::atol(text.substr(a + 1, b - a - 1).c_str());
        r.args = text.substr(b + 1);
        if (r.op.empty() || r.time > now + 5 || now - r.time > maxAgeSeconds) continue;
        out.push_back(std::move(r));
    }
    std::sort(out.begin(), out.end(), [](const GuiCallRequest &x, const GuiCallRequest &y) { return x.time < y.time; });
    return out;
}

bool hasGuiCalls(const std::string &dir) {
    DIR *d = opendir(dir.c_str());
    if (!d) return false;
    bool found = false;
    while (const dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.compare(0, 9, kCall) == 0 && !endsWith(name, ".new")) { found = true; break; }
    }
    closedir(d);
    return found;
}

void writeGuiReply(const std::string &dir, const std::string &id, int status, const std::string &body) {
    if (!safeId(id)) return;
    mkdir(dir.c_str(), 0755);
    writeAtomically(dir + "/" + kReply + id, std::to_string(status) + "\n" + body);
}

bool takeGuiReply(const std::string &dir, const std::string &id, int &status, std::string &body) {
    if (!safeId(id)) return false;
    const std::string path = dir + "/" + kReply + id;
    std::string text;
    if (!readAll(path, text)) return false;
    unlink(path.c_str());
    const size_t nl = text.find('\n');
    if (nl == std::string::npos) return false;
    status = std::atoi(text.substr(0, nl).c_str());
    body = text.substr(nl + 1);
    return status > 0;
}

void withdrawGuiCall(const std::string &dir, const std::string &id) {
    if (safeId(id)) unlink((dir + "/" + kCall + id).c_str());
}

std::shared_ptr<GuiLink> makeGuiLink(const std::string &dir) { return std::make_shared<FileGuiLink>(dir); }

}  // namespace api
