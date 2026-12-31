#include "FolderTabs.h"

#include <fstream>
#include <vector>

#include "DebugLog.h"
#include "SafeFileWrite.h"
#include "SettingsText.h"
#include "Storage.h"

using namespace settingstext;

FolderTabs &FolderTabs::shared() {
    static FolderTabs tabs = [] { FolderTabs t; t.load(); return t; }();
    return tabs;
}

void FolderTabs::load(const std::string &file) {
    file_ = file;
    options_.clear();
    db::Database *database = storage::settings(file_, kDefaultFile);
    if (database && db::values(*database, db::Store::Options, kFolderTabs, options_)) return;

    std::ifstream in(file_);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    options_ = folderTabOptions(lines);
}

std::string FolderTabs::chosen(const std::string &system) const {
    const auto have = options_.find(kFolderChosen + system);
    return have == options_.end() ? std::string() : have->second;
}

void FolderTabs::choose(const std::string &system, const std::string &folder) {
    if (chosen(system) != folder) set(kFolderChosen + system, folder);
}

bool FolderTabs::hidden(const std::string &system, const std::string &folder) const {
    return options_.count(kFolderHidden + system + "/" + folder) > 0;
}

void FolderTabs::setHidden(const std::string &system, const std::string &folder, bool hide) {
    if (hidden(system, folder) != hide) set(kFolderHidden + system + "/" + folder, hide ? "1" : "");
}

void FolderTabs::set(const std::string &name, const std::string &value) {
    if ((name + value).find_first_of("\t\r\n") != std::string::npos) return;   // no folder of the game list has these
    if (value.empty()) options_.erase(name);
    else options_[name] = value;
    db::Database *database = storage::settings(file_, kDefaultFile);
    if (database && db::setValue(*database, db::Store::Options, name, value)) return;
    if (!SafeFileWrite::atomicWrite(file_, folderTabText(options_))) DebugLog::warn("folder tabs: cannot write " + file_);
}
