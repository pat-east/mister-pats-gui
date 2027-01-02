#pragma once

// The game list in SQLite. Catalogues and lists are read from the database. A scan and the small amendments run through GameDatabase's own
// code in a working directory in memory (tmpfs), and the result is taken over: the scan's logic exists once.

#include "GameDatabase.h"
#include "db/Database.h"

class DbGameDatabase : public GameDatabase {
public:
    DbGameDatabase(const std::string &databaseFile, const std::string &workingDirectory, bool takeOver)
        : GameDatabase(workingDirectory), file_(databaseFile), takeOver_(takeOver) {}

    bool exists() const override;
    bool load() override;
    std::vector<std::string> pathsFor(const std::string &key) const override;
    std::vector<std::string> shownPathsFor(const std::string &key) const override;
    bool needsRomIds() const override { return true; }
    void savedRomIds(const std::string &key, RomIds &ids) const override;
    GameEntries entriesFor(const std::string &key) const override;
    std::vector<DatabaseGroup> groupsFor(const std::string &file) const override;
    bool finishCommit() override;
    bool amendArcade(const ArcadeChange &change, bool *changed = nullptr) override;
    bool amendSystem(const std::string &systemKey, const std::string &gamePath, bool *listed = nullptr) override;
    bool removeSystemGame(const std::string &systemKey, const std::string &gamePath, bool *removed = nullptr) override;

private:
    db::Database *database() const;
    // `reread`: the file or folder, or the system, the change is about: its ids are read again, all others are taken from the database.
    bool amend(const std::function<bool(GameDatabase &)> &change, const std::string &rereadPath, const std::string &rereadSystem);

    std::string file_;
    bool takeOver_;   // the device's database: the flat files are taken over the first time
    bool leftOut(const std::string &path) const;
    std::vector<std::string> skips_;   // what the paths of left-out files contain
};
