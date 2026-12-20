#pragma once

// Facts about the device and about the GUI's set-up, and the reboot (GET /mister, POST /mister/reboot, GET /gui). Behind an interface so the
// tests never read a real /proc and never reboot anything. The real one is DeviceFacts (DeviceFacts.cpp).

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace api {

struct StorageFact {
    std::string name;
    unsigned long long totalBytes = 0, freeBytes = 0;
};

struct MisterFacts {
    std::string hostname, mainVersion;
    std::vector<std::string> addresses;
    long uptimeSeconds = 0;
    unsigned long long memoryTotal = 0, memoryFree = 0;
    std::vector<StorageFact> storage;
    std::vector<std::pair<std::string, std::string>> facts;   // label, value; an empty value is a group heading
};

struct GuiFeatures {
    bool theGamesDb = false, screenScraper = false, retroAchievements = false, discDrive = false;
    std::string pinnedVersion;   // empty: none
};

class MisterFactsSource {
public:
    virtual ~MisterFactsSource() = default;
    virtual MisterFacts mister() = 0;
    virtual GuiFeatures features() = 0;
    // Syncs the card and restarts the hardware shortly after returning, so the answer can still go out.
    virtual bool reboot(std::string &error) = 0;
};

std::shared_ptr<MisterFactsSource> makeMisterFacts();

}  // namespace api
