#include "api/LaunchInbox.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace api {
namespace {

std::string oneLine(std::string text) {
    for (char &c : text) if (c == '\n' || c == '\r') c = ' ';
    return text;
}

bool writeAtomically(const std::string &path, const std::string &text) {
    const std::string temporary = path + ".new";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    const ssize_t n = write(fd, text.data(), text.size());
    close(fd);
    if (n != ssize_t(text.size()) || std::rename(temporary.c_str(), path.c_str()) != 0) { unlink(temporary.c_str()); return false; }
    return true;
}

std::map<std::string, std::string> readPairs(const std::string &path) {
    std::map<std::string, std::string> pairs;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq != std::string::npos) pairs[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return pairs;
}

std::string requestPath(const std::string &dir) { return dir + "/launch-request"; }
std::string resultPath(const std::string &dir) { return dir + "/launch-result"; }

}  // namespace

bool writeLaunchRequest(const std::string &dir, const LaunchRequest &r) {
    mkdir(dir.c_str(), 0755);
    unlink(resultPath(dir).c_str());   // an answer to an earlier request is not the answer to this one
    std::ostringstream out;
    out << "id=" << oneLine(r.id) << "\nsystem=" << oneLine(r.system) << "\ngame=" << oneLine(r.game) << "\nversion=" << oneLine(r.version)
        << "\ntitle=" << oneLine(r.title) << "\ntime=" << r.time << "\n";
    return writeAtomically(requestPath(dir), out.str());
}

bool hasLaunchRequest(const std::string &dir) {
    struct stat st;
    return stat(requestPath(dir).c_str(), &st) == 0;
}

bool takeLaunchRequest(const std::string &dir, LaunchRequest &out, long maxAgeSeconds) {
    const std::string path = requestPath(dir);
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return false;
    const std::map<std::string, std::string> p = readPairs(path);
    unlink(path.c_str());   // taken: it is never started twice
    auto at = [&](const char *key) { const auto f = p.find(key); return f == p.end() ? std::string() : f->second; };
    out.id = at("id");
    out.system = at("system");
    out.game = at("game");
    out.version = at("version");
    out.title = at("title");
    out.time = std::atol(at("time").c_str());
    if (out.id.empty() || out.system.empty() || out.game.empty()) return false;
    const long now = long(std::time(nullptr));
    return out.time <= now + 5 && now - out.time <= maxAgeSeconds;
}

void writeLaunchResult(const std::string &dir, const std::string &id, const LaunchResult &result) {
    mkdir(dir.c_str(), 0755);
    const char *kind = result.kind == LaunchResult::Started ? "started" : result.kind == LaunchResult::NeedsVersion ? "needs_version" : "failed";
    writeAtomically(resultPath(dir), "id=" + oneLine(id) + "\nresult=" + kind + "\nerror=" + oneLine(result.error) + "\n");
}

bool readLaunchResult(const std::string &dir, const std::string &id, LaunchResult &out) {
    const std::map<std::string, std::string> p = readPairs(resultPath(dir));
    const auto idAt = p.find("id");
    if (idAt == p.end() || idAt->second != id) return false;
    const auto r = p.find("result");
    const std::string kind = r == p.end() ? std::string() : r->second;
    out.kind = kind == "started" ? LaunchResult::Started : kind == "needs_version" ? LaunchResult::NeedsVersion : LaunchResult::Failed;
    const auto e = p.find("error");
    out.error = e == p.end() ? std::string() : e->second;
    return true;
}

void clearLaunchFiles(const std::string &dir) {
    unlink(requestPath(dir).c_str());
    unlink(resultPath(dir).c_str());
}

}  // namespace api
