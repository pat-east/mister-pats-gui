#include "bridge/settings/AppMigration.h"

#include <string>

#include "DebugLog.h"
#include "Storage.h"

patsgui::MigrationPlan AppMigration::plan() const {
    if (state_ != State::Idle) return plan_;   // what was counted before the change of sides
    Context &context = env_.context;
    patsgui::MigrationPlan plan;
    plan.systems = context.library.systems().size();
    for (const GameSystem &system : context.library.systems()) plan.games += context.library.pathsOf(system).size();
    plan.favorites = context.favorites.size();
    plan.recent = context.history.size();
    plan.playlists = context.playlists.lists().size();
    plan_ = plan;
    return plan;
}

void AppMigration::start() {
    if (state_ == State::Running || state_ == State::Done) return;
    if (worker_.joinable()) worker_.join();
    plan();
    state_ = State::Running;
    DebugLog::info("library update: started");
    result_ = 0;
    permille_ = 0;
    worker_ = std::thread([this] { result_ = storage::migrate([this](float done) { permille_ = int(done * 1000.0f); }) ? 1 : -1; });
}

patsgui::MigrationService::State AppMigration::update() {
    if (state_ != State::Running || result_ == 0) return state_;
    DebugLog::info(std::string("library update: import ") + (result_ < 0 ? "failed" : "done"));
    worker_.join();
    if (result_ < 0) return state_ = State::Failed;
    storage::latch();   // no longer pending: the database side from here on
    env_.context.library.reopen(storage::useSqlite());
    DebugLog::info("library update: library reopened on the database");
    if (env_.context.settingsHost.reloadLibrary) env_.context.settingsHost.reloadLibrary();
    DebugLog::info("library update: GUI reloaded");
    return state_ = State::Done;
}
