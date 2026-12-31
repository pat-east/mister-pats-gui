#include "api/ApiConfig.h"
#include "KeptFile.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "api/ApiToken.h"

namespace api {
namespace {

std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool allDigits(const std::string &s) {
    if (s.empty() || s.size() > 6) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

}  // namespace

bool validPort(int port) { return port >= kMinPort && port <= kMaxPort; }

bool parseConfig(const std::string &text, ApiConfig &out) {
    ApiConfig config;
    bool haveToken = false;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "token") {
            if (!validToken(value)) return false;
            config.token = normalizeToken(value);
            haveToken = true;
        } else if (key == "port") {
            if (!allDigits(value) || !validPort(std::atoi(value.c_str()))) return false;
            config.port = std::atoi(value.c_str());
        } else if (key == "control") config.allowControl = value == "1";
        else if (key == "manage") config.allowManageGames = value == "1";
        else if (key == "mcp") config.mcp = value != "0";
    }
    if (!haveToken) return false;
    out = config;
    return true;
}

std::string formatConfig(const ApiConfig &c) {
    std::ostringstream out;
    out << "token=" << c.token << "\nport=" << c.port << "\ncontrol=" << (c.allowControl ? 1 : 0) << "\nmanage=" << (c.allowManageGames ? 1 : 0)
        << "\nmcp=" << (c.mcp ? 1 : 0) << "\n";
    return out.str();
}

LoadResult loadConfig(const std::string &file, ApiConfig &out) {
    std::string kept;
    bool exists = false;
    if (keptfile::read(file, exists, kept)) {
        if (!exists) return LoadResult::Missing;
    } else {
        std::ifstream in(file);
        if (!in) return LoadResult::Missing;
        std::ostringstream text;
        text << in.rdbuf();
        kept = text.str();
    }
    return parseConfig(kept, out) ? LoadResult::Ok : LoadResult::Broken;
}

bool saveConfig(const std::string &file, const ApiConfig &config) {
    if (!validToken(config.token) || !validPort(config.port)) return false;
    if (keptfile::write(file, formatConfig(config))) return true;
    const std::string temporary = file + ".new";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const std::string content = formatConfig(config);
    size_t done = 0;
    bool ok = true;
    while (done < content.size()) {
        const ssize_t n = write(fd, content.data() + done, content.size() - done);
        if (n <= 0) { ok = false; break; }
        done += size_t(n);
    }
    ok = ok && fsync(fd) == 0;
    close(fd);
    if (!ok || std::rename(temporary.c_str(), file.c_str()) != 0) { unlink(temporary.c_str()); return false; }
    return true;
}

}  // namespace api
