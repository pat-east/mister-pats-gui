#include "api/Refresh.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace api {

void touchRefresh(const std::string &dir) {
    static std::atomic<unsigned> counter{0};
    mkdir(dir.c_str(), 0755);
    const std::string path = dir + "/refresh", temporary = path + ".new";
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const std::string text = std::to_string(now) + "-" + std::to_string(++counter) + "\n";
    const int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return;
    const ssize_t n = write(fd, text.data(), text.size());
    close(fd);
    if (n != ssize_t(text.size()) || std::rename(temporary.c_str(), path.c_str()) != 0) unlink(temporary.c_str());
}

bool refreshChanged(const std::string &dir, std::string &seen) {
    std::ifstream in(dir + "/refresh");
    std::string now;
    std::getline(in, now);
    if (now == seen) return false;
    seen = now;   // the first look after the GUI starts also reloads: harmless, and no change is missed
    return !now.empty();
}

}  // namespace api
