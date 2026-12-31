#include "DbGameLibrary.h"

#include <utility>

#include "DbGameDatabase.h"
#include "Storage.h"

namespace {
std::unique_ptr<GameDatabase> gameList(const std::string &directory) {
    const bool device = directory == GameDatabase::kDirectory;
    return std::unique_ptr<GameDatabase>(new DbGameDatabase(device ? storage::kDatabaseFile : directory + ".db",
                                                            device ? "/tmp/mister-pat-gamelist" : directory + ".work", device));
}
}  // namespace

DbGameLibrary::DbGameLibrary(const std::string &databaseDirectory) : legacy_(gameList(databaseDirectory)) {}

bool DbGameLibrary::load() { return legacy_.load(); }
bool DbGameLibrary::usingDatabase() const { return legacy_.usingDatabase(); }
const GameDatabase &DbGameLibrary::database() const { return legacy_.database(); }
const std::vector<GameSystem> &DbGameLibrary::systems() const { return legacy_.systems(); }
const std::vector<Game> &DbGameLibrary::gamesOf(const GameSystem &system, bool organizeVersions) const { return legacy_.gamesOf(system, organizeVersions); }
void DbGameLibrary::prepareGameCache(bool organizeVersions, const std::function<void(float)> &progress) const { legacy_.prepareGameCache(organizeVersions, progress); }
void DbGameLibrary::clearPersistentGameCache() const { legacy_.clearPersistentGameCache(); }
void DbGameLibrary::dropGames() { legacy_.dropGames(); }
std::vector<std::string> DbGameLibrary::pathsOf(const GameSystem &system) const { return legacy_.pathsOf(system); }
bool DbGameLibrary::pathsPreSorted(const GameSystem &system) const { return legacy_.pathsPreSorted(system); }
bool DbGameLibrary::hasGames(const GameSystem &system) const { return legacy_.hasGames(system); }
void DbGameLibrary::setScanningAllowed(bool allowed) { legacy_.setScanningAllowed(allowed); }
bool DbGameLibrary::scanningAllowed() const { return legacy_.scanningAllowed(); }
const GameSystem *DbGameLibrary::findSystem(const std::string &name) const { return legacy_.findSystem(name); }
void DbGameLibrary::setCoreAssociations(CoreAssociations *associations) { legacy_.setCoreAssociations(associations); }
void DbGameLibrary::applyCoreAssociations() { legacy_.applyCoreAssociations(); }
std::vector<BaseGameLibrary::SystemCore> DbGameLibrary::systemCores() { return legacy_.systemCores(); }
std::vector<BaseGameLibrary::CoreChoice> DbGameLibrary::coreChoices(const std::string &systemKey) { return legacy_.coreChoices(systemKey); }
bool DbGameLibrary::chooseCore(const std::string &systemKey, const std::string &choiceId) { return legacy_.chooseCore(systemKey, choiceId); }
void DbGameLibrary::setAutomaticCoreHook(std::function<std::string(const std::string &)> hook) { legacy_.setAutomaticCoreHook(std::move(hook)); }
void DbGameLibrary::setCoreRoots(std::vector<std::string> roots) { legacy_.setCoreRoots(std::move(roots)); }
const GameSystem *DbGameLibrary::arcadeSystem() const { return legacy_.arcadeSystem(); }
const GameSystem *DbGameLibrary::systemForPath(const std::string &path) const { return legacy_.systemForPath(path); }
