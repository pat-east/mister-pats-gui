#pragma once

// Today's way: the systems and games come from the game list in flat files (GameDatabase); without one the catalogue is empty until the game list
// is built.

#include <memory>

#include "BaseGameLibrary.h"

class LegacyGameLibrary : public BaseGameLibrary {
public:
    explicit LegacyGameLibrary(const std::string &databaseDirectory = GameDatabase::kDirectory)
        : database_(new GameDatabase(databaseDirectory)) {}
    // The same library over another game list (DbGameLibrary).
    explicit LegacyGameLibrary(std::unique_ptr<GameDatabase> database) : database_(std::move(database)) {}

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
    struct CoreEntry {
        std::string key;      // normalised name used for matching
        std::string relPath;  // e.g. "_Console/SNES"
    };

    const std::vector<Game> &keep(const std::string &cacheKey, const GameSystem &system, std::vector<Game> games, bool organizeVersions) const;
    void indexCores();
    std::string matchCore(const GameSystem &system) const;
    bool loadFromDatabase();
    void applySlotDefaults();
    void applyOverrides();

    std::vector<GameSystem> systems_;
    std::vector<CoreEntry> cores_;
    std::unique_ptr<GameDatabase> database_;
    // A system of the database whose few recorded files could all be core support files (a boot ROM, a database
    // file) is not a system with games; answered once per system and kept (see hasGames).
    mutable std::map<std::string, bool> dbHasGames_;
    CoreIndex scanCores() const;
    std::string automaticFor(const std::vector<CoreIndex::Build> &builds, const std::string &scanned) const;
    CoreAssociations *associations_ = nullptr;
    std::vector<std::string> coreRoots_;
    std::function<std::string(const std::string &)> automaticHook_;
    bool usingDatabase_ = false;
    bool scanningAllowed_ = false;
    mutable std::map<std::string, std::vector<Game>> gamesCache_;
};
