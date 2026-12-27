#include "bridge/settings/AppMigration.h"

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
    result_ = 0;
    worker_ = std::thread([this] { result_ = storage::migrate() ? 1 : -1; });
}

patsgui::MigrationService::State AppMigration::update() {
    if (state_ != State::Running || result_ == 0) return state_;
    worker_.join();
    if (result_ < 0) return state_ = State::Failed;
    storage::latch();   // no longer pending: the database side from here on
    env_.context.library.reopen(storage::useSqlite());
    if (env_.context.settingsHost.reloadLibrary) env_.context.settingsHost.reloadLibrary();
    return state_ = State::Done;
}
