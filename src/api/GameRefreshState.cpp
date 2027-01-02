#include "api/GameRefreshState.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace api {
namespace {

std::string fileOf(const std::string &dir, const std::string &entryId, const char *kind) {
    // The id comes from the database (hex); nothing else becomes a file name.
    if (dir.empty() || entryId.empty() || entryId.find_first_not_of("0123456789abcdef") != std::string::npos) return std::string();
    return dir + "/" + kind + "-" + entryId;
}

void write(const std::string &dir, const std::string &entryId, const char *kind, const std::string &json) {
    const std::string path = fileOf(dir, entryId, kind);
    if (path.empty()) return;
    mkdir(dir.c_str(), 0700);
    const std::string part = path + ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << long(getpid()) << '\n' << json << '\n';
        if (!out) { std::remove(part.c_str()); return; }
    }
    std::rename(part.c_str(), path.c_str());
}

std::string read(const std::string &dir, const std::string &entryId, const char *kind) {
    const std::string path = fileOf(dir, entryId, kind);
    std::ifstream in(path, std::ios::binary);
    std::string pid, json;
    if (path.empty() || !std::getline(in, pid) || !std::getline(in, json) || json.empty()) return "{\"phase\":\"idle\",\"results\":[]}";
    const long writer = std::atol(pid.c_str());
    if (json.find("\"phase\":\"running\"") != std::string::npos && (writer <= 0 || (kill(pid_t(writer), 0) != 0 && errno == ESRCH)))
        return "{\"phase\":\"failed\",\"results\":[],\"detail\":\"The request was interrupted: the menu GUI ended. Ask again.\"}";
    return json;
}

}  // namespace

void writeRefreshState(const std::string &dir, const std::string &entryId, const std::string &json) { write(dir, entryId, "refresh", json); }
std::string readRefreshState(const std::string &dir, const std::string &entryId) { return read(dir, entryId, "refresh"); }
void writeMatchState(const std::string &dir, const std::string &entryId, const std::string &json) { write(dir, entryId, "matches", json); }
std::string readMatchState(const std::string &dir, const std::string &entryId) { return read(dir, entryId, "matches"); }

}  // namespace api
