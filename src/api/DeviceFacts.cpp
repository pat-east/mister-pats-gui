#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>

#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <unistd.h>

#include "api/MisterFacts.h"
#include "MainBinary.h"
#include "SystemInfo.h"

namespace api {
namespace {

bool fileHas(const std::string &path, const std::string &needle) {
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) if (line.find(needle) != std::string::npos) return true;
    return false;
}

bool exists(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

class DeviceFacts : public MisterFactsSource {
public:
    MisterFacts mister() override {
        SystemInfo info;
        info.update(10.0f);
        MisterFacts f;
        // The stamp the GUI shows next to its version. Read once: a new Main comes with a restart.
        static const std::string mainStamp = MainBinary::stampOf(MainBinary::Paths().installed());
        f.mainVersion = mainStamp;
        char host[128] = "";
        if (gethostname(host, sizeof host - 1) == 0) f.hostname = host;
        f.uptimeSeconds = info.uptimeSeconds();
        f.memoryTotal = info.memoryTotalBytes();
        f.memoryFree = info.memoryTotalBytes() - info.memoryUsedBytes();
        ifaddrs *list = nullptr;
        if (getifaddrs(&list) == 0) {
            for (ifaddrs *i = list; i; i = i->ifa_next) {
                if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK)) continue;
                char buffer[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr, buffer, sizeof buffer);
                f.addresses.push_back(buffer);
            }
            freeifaddrs(list);
        }
        for (const SystemInfo::Volume &v : info.volumes()) {
            std::string name = v.path;
            if (name == "/media/fat") name = "SD card";
            else if (name.compare(0, 10, "/media/usb") == 0) name = "USB " + name.substr(10);
            f.storage.push_back({name, v.totalBytes, v.freeBytes});
        }
        f.facts.push_back({"Machine", ""});
        f.facts.push_back({"Processor", info.cpuModel()});
        f.facts.push_back({"Memory", SystemInfo::formatBytes(info.memoryTotalBytes())});
        f.facts.push_back({"Running for", SystemInfo::formatDuration(info.uptimeSeconds())});
        f.facts.push_back({"Networking", ""});
        if (!info.ethernetAddress().empty()) f.facts.push_back({"Ethernet", info.ethernetAddress()});
        if (!info.wifiAddress().empty()) f.facts.push_back({"Wi-Fi", info.wifiAddress() + (info.wifiNetwork().empty() ? "" : " (" + info.wifiNetwork() + ")")});
        return f;
    }

    GuiFeatures features() override {
        GuiFeatures g;
        const std::string root = "/media/fat/mister-pat/";
        g.theGamesDb = fileHas(root + "thegamesdb-settings.ini", "apikey=\"") && !fileHas(root + "thegamesdb-settings.ini", "apikey=\"\"");
        g.screenScraper = exists(root + "screenscraper-fr-settings.ini");
        g.retroAchievements = exists("/media/fat/retroachievements.cfg");
        g.discDrive = exists("/dev/sr0");
        return g;
    }

    bool reboot(std::string &error) override {
        std::thread([] {
            std::this_thread::sleep_for(std::chrono::seconds(1));   // the answer goes out first
            ::sync();
            ::reboot(RB_AUTOBOOT);
        }).detach();
        (void)error;
        return true;
    }
};

}  // namespace

std::shared_ptr<MisterFactsSource> makeMisterFacts() { return std::make_shared<DeviceFacts>(); }

}  // namespace api
