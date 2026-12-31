#pragma once

// The SQLite side: the same library over the game list in the database (DbGameDatabase). The directory is the device's, or a scratch one (tests),
// whose database then lies next to it.

#include "LegacyGameLibrary.h"

class DbGameLibrary : public BaseGameLibrary {
public:
    explicit DbGameLibrary(const std::string &databaseDirectory = GameDatabase::kDirectory);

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
    LegacyGameLibrary legacy_;
};
