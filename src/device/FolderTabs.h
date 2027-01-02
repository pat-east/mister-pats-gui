#pragma once

#include "Paths.h"

#include <map>
#include <string>

// What the user chose on the folder row of the Games tab: the folder last shown and the hidden folders, for each system. A system is named
// by its database key, a folder by SubFolders::Folder::key. Saved at once: options in the database, or folder-tabs.txt (SettingsText.h).
class FolderTabs {
public:
    static FolderTabs &shared();   // read at the first use

    void load(const std::string &file = kDefaultFile);

    std::string chosen(const std::string &system) const;   // empty: all games
    void choose(const std::string &system, const std::string &folder);
    bool hidden(const std::string &system, const std::string &folder) const;
    void setHidden(const std::string &system, const std::string &folder, bool hidden);

    static constexpr const char *kDefaultFile = MISTER_PAT_ROOT "/folder-tabs.txt";

private:
    void set(const std::string &name, const std::string &value);   // an empty value removes it

    std::map<std::string, std::string> options_;   // as in the database
    std::string file_ = kDefaultFile;
};
