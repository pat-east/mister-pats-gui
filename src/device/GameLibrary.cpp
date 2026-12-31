#include "GameLibrary.h"

#include <utility>

#include "DbGameLibrary.h"
#include "LegacyGameLibrary.h"

GameLibrary::GameLibrary(const std::string &databaseDirectory, bool useSqlite) : usingSqlite_(useSqlite), directory_(databaseDirectory) {
    reopen(useSqlite);
}

void GameLibrary::reopen(bool useSqlite) {
    usingSqlite_ = useSqlite;
    if (useSqlite) side_.reset(new DbGameLibrary(directory_));
    else side_.reset(new LegacyGameLibrary(directory_));
    if (associations_) side_->setCoreAssociations(associations_);
}

bool GameLibrary::load() { return side_->load(); }
bool GameLibrary::usingDatabase() const { return side_->usingDatabase(); }
const GameDatabase &GameLibrary::database() const { return side_->database(); }
const std::vector<GameSystem> &GameLibrary::systems() const { return side_->systems(); }
const std::vector<Game> &GameLibrary::gamesOf(const GameSystem &system, bool organizeVersions) const { return side_->gamesOf(system, organizeVersions); }
void GameLibrary::prepareGameCache(bool organizeVersions, const std::function<void(float)> &progress) const { side_->prepareGameCache(organizeVersions, progress); }
void GameLibrary::clearPersistentGameCache() const { side_->clearPersistentGameCache(); }
void GameLibrary::dropGames() { side_->dropGames(); }
std::vector<std::string> GameLibrary::pathsOf(const GameSystem &system) const { return side_->pathsOf(system); }
bool GameLibrary::pathsPreSorted(const GameSystem &system) const { return side_->pathsPreSorted(system); }
bool GameLibrary::hasGames(const GameSystem &system) const { return side_->hasGames(system); }
void GameLibrary::setScanningAllowed(bool allowed) { side_->setScanningAllowed(allowed); }
bool GameLibrary::scanningAllowed() const { return side_->scanningAllowed(); }
const GameSystem *GameLibrary::findSystem(const std::string &name) const { return side_->findSystem(name); }
void GameLibrary::setCoreAssociations(CoreAssociations *associations) {
    associations_ = associations;
    side_->setCoreAssociations(associations);
}
void GameLibrary::applyCoreAssociations() { side_->applyCoreAssociations(); }
std::vector<BaseGameLibrary::SystemCore> GameLibrary::systemCores() { return side_->systemCores(); }
std::vector<BaseGameLibrary::CoreChoice> GameLibrary::coreChoices(const std::string &systemKey) { return side_->coreChoices(systemKey); }
bool GameLibrary::chooseCore(const std::string &systemKey, const std::string &choiceId) { return side_->chooseCore(systemKey, choiceId); }
void GameLibrary::setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) { side_->setAutomaticCoreHook(std::move(hook)); }
void GameLibrary::setCoreRoots(std::vector<std::string> roots) { side_->setCoreRoots(std::move(roots)); }
const GameSystem *GameLibrary::arcadeSystem() const { return side_->arcadeSystem(); }
const GameSystem *GameLibrary::systemForPath(const std::string &path) const { return side_->systemForPath(path); }
