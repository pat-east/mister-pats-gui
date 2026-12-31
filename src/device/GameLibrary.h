#pragma once

// The game library everything else uses: draws from LegacyGameLibrary or DbGameLibrary. Which one is decided when it is made, so the GUI follows
// a change of the switch at its next start.

#include <memory>

#include "BaseGameLibrary.h"
#include "Storage.h"

class GameLibrary : public BaseGameLibrary {
public:
    explicit GameLibrary(const std::string &databaseDirectory = GameDatabase::kDirectory, bool useSqlite = storage::useSqlite());

    bool usingSqlite() const { return usingSqlite_; }
    // Changes the side (after the library update); load() afterwards.
    void reopen(bool useSqlite);

    bool load() override;
    bool usingDatabase() const override;
    const GameDatabase &database() const override;
    const std::vector<GameSystem> &systems() const override;
    const std::vector<Game> &gamesOf(const GameSystem &system, bool organizeVersions = true) const override;
    void prepareGameCache(bool organizeVersions = true, const std::function<void(float)> &progress = nullptr) const override;
    void clearPersistentGameCache() const override;
    void dropGames() override;
    std::vector<std::string> pathsOf(const GameSystem &system) const override;
    bool pathsPreSorted(const GameSystem &system) const override;
    bool hasGames(const GameSystem &system) const override;
    void setScanningAllowed(bool allowed) override;
    bool scanningAllowed() const override;
    const GameSystem *findSystem(const std::string &name) const override;
    void setCoreAssociations(CoreAssociations *associations) override;
    void applyCoreAssociations() override;
    std::vector<SystemCore> systemCores() override;
    std::vector<CoreChoice> coreChoices(const std::string &systemKey) override;
    bool chooseCore(const std::string &systemKey, const std::string &choiceId) override;
    void setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) override;
    void setCoreRoots(std::vector<std::string> roots) override;
    const GameSystem *arcadeSystem() const override;
    const GameSystem *systemForPath(const std::string &path) const override;

private:
    bool usingSqlite_;
    std::unique_ptr<BaseGameLibrary> side_;
    std::string directory_;
    CoreAssociations *associations_ = nullptr;
};
