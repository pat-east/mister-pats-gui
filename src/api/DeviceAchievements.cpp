#include "api/ApiService.h"
#include "bridge/RaAnswer.h"

namespace api {

std::function<bool(const std::string &, std::string &)> makeSavedAchievements() {
    return [](const std::string &path, std::string &body) { return apigui::savedAchievements(RaFiles::Paths(), path, body); };
}

}  // namespace api
