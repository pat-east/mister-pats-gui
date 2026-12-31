#include "HiddenSystems.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "SettingsText.h"
#include "Storage.h"

bool HiddenSystems::load(const std::string &file) {
    file_ = file;
    names_.clear();

    std::map<std::string, std::string> options;
    db::Database *database = storage::settings(file_, kDefaultFile);
    if (database && db::values(*database, db::Store::Options, settingstext::kHidden, options)) {
        for (const auto &option : options) names_.push_back(option.first.substr(std::string(settingstext::kHidden).size()));
        return true;
    }

    std::ifstream in(file_);
    if (!in) return false;

    std::string line;
    while (std::getline(in, line)) {
        // Trim a trailing carriage return, in case the file was ever touched from Windows.
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (!line.empty()) names_.push_back(line);
    }

    return true;
}

bool HiddenSystems::save() const {
    if (db::Database *database = storage::settings(file_, kDefaultFile))
        if (db::replaceValues(*database, db::Store::Options, settingstext::kHidden, settingstext::hiddenOptions(names_))) return true;

    std::ofstream out(file_, std::ios::trunc);
    if (!out) {
        std::printf("hidden-systems: cannot write %s\n", file_.c_str());
        return false;
    }

    for (const std::string &name : names_) out << name << '\n';
    return true;
}

bool HiddenSystems::contains(const std::string &systemName) const {
    return std::find(names_.begin(), names_.end(), systemName) != names_.end();
}

void HiddenSystems::toggle(const std::string &systemName) {
    const auto it = std::find(names_.begin(), names_.end(), systemName);

    if (it != names_.end()) names_.erase(it);
    else names_.push_back(systemName);

    save();
}
