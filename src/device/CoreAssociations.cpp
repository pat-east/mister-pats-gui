#include "CoreAssociations.h"

#include <fstream>
#include <sstream>

#include "SafeFileWrite.h"

namespace {
const char *kHeader = "mister-pat core-associations 1";
}

void CoreAssociations::load() {
    choices_.clear();
    std::ifstream in(file_);
    std::string line;
    if (!in || !std::getline(in, line) || line != kHeader) return;
    while (std::getline(in, line)) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
        choices_[CoreIndex::normalise(line.substr(0, tab))] = line.substr(tab + 1);
    }
}

std::string CoreAssociations::chosen(const std::string &systemKey) const {
    const auto it = choices_.find(CoreIndex::normalise(systemKey));
    return it == choices_.end() ? std::string() : it->second;
}

bool CoreAssociations::choose(const std::string &systemKey, const std::string &buildId) {
    const std::string key = CoreIndex::normalise(systemKey);
    if (key.empty()) return false;
    const std::map<std::string, std::string> before = choices_;
    if (buildId.empty()) choices_.erase(key);
    else choices_[key] = buildId;
    if (save()) return true;
    choices_ = before;
    return false;
}

std::string CoreAssociations::coreFor(const std::string &systemKey, const std::string &automatic,
                                      const CoreIndex &cores, const std::vector<CoreIndex::Build> &builds) const {
    const std::string id = chosen(systemKey);
    if (id.empty()) return automatic;
    const CoreIndex::Build *build = cores.buildById(builds, id);
    return build ? build->path : automatic;
}

bool CoreAssociations::save() const {
    std::ostringstream out;
    out << kHeader << "\n";
    for (const auto &choice : choices_) out << choice.first << "\t" << choice.second << "\n";
    return SafeFileWrite::atomicWrite(file_, out.str());
}
