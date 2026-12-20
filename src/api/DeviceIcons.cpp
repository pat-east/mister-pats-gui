#include <algorithm>
#include <cstring>

#include "api/IconSource.h"
#include "app/PlaylistIcons.h"
#include "ui-framework/kit/Icons.h"

namespace api {
namespace {

class DeviceIcons : public IconSource {
public:
    std::vector<std::string> playlistIcons() override {
        std::vector<std::string> out;
        const char *const *icons = patsgui::playlistIcons();
        for (int i = 0; i < patsgui::kPlaylistIconCount; ++i) out.push_back(icons[i]);
        return out;
    }
    std::vector<std::string> allIcons() override {
        std::vector<std::string> out;
        for (int i = 0; i < ui::kIconSourceCount; ++i) out.push_back(ui::kIconSources[i].name);
        return out;   // the table is sorted by name
    }
    bool svg(const std::string &name, std::string &out) override {
        for (int i = 0; i < ui::kIconSourceCount; ++i) if (name == ui::kIconSources[i].name) { out = ui::kIconSources[i].svg; return true; }
        return false;
    }
};

}  // namespace

std::shared_ptr<IconSource> makeIconSource() { return std::make_shared<DeviceIcons>(); }

}  // namespace api
