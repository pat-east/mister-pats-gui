#include <memory>

#include "api/ApiService.h"
#include "bridge/RaLookupService.h"
#include "Preferences.h"

namespace api {

namespace {
class DeviceAchievements : public AchievementSource {
public:
    std::string answer(const RaRom &rom, bool refresh) override { return lookup_.answer(rom.core, rom.file, refresh); }

private:
    apigui::RaLookupService lookup_{RaFiles::Paths(), [] {
        Preferences preferences;
        preferences.load();
        return preferences.retroAchievementsEnabled();
    }};
};
}  // namespace

std::shared_ptr<AchievementSource> makeAchievementSource() { return std::make_shared<DeviceAchievements>(); }

}  // namespace api
