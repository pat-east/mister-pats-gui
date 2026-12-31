// The library update of existing users (src/app/Migration.cpp), hosted like the first start.

#include "app/Migration.h"
#include "app/tests/Test.h"
#include "app/tests/Rig.h"

namespace tt {
namespace {

TEST(migration_start_to_done) {
    Rig r;
    CHECK(r.openFirstRunAt("migration"));
    CHECK_EQ(r.id(), int(patsgui::kMigrationOffer));
    CHECK_EQ(r.hintLine(), std::string("A Start | B Skip"));
    r.keys("a");
    CHECK_EQ(r.id(), int(patsgui::kMigrationWorking));
    CHECK_EQ(r.ss.migration.starts, 1);
    r.keys("b");                                    // one short transaction: it cannot be stopped
    CHECK_EQ(r.id(), int(patsgui::kMigrationWorking));
    r.wait(1.0f);
    CHECK_EQ(r.id(), int(patsgui::kMigrationDone));
    r.keys("a");
    CHECK(!r.active());
    CHECK_EQ(r.onboarding().completes, 0);          // nothing to do with the first start
}

TEST(migration_not_now) {
    Rig r;
    CHECK(r.openFirstRunAt("migration"));
    r.keys("b");
    CHECK(!r.active());
    CHECK_EQ(r.ss.migration.starts, 0);
}

TEST(migration_failed_and_again) {
    Rig r;
    r.ss.migration.fail = true;
    CHECK(r.openFirstRunAt("migration"));
    r.keys("a");
    r.wait(1.0f);
    CHECK_EQ(r.id(), int(patsgui::kMigrationFailed));
    r.ss.migration.fail = false;
    r.keys("a");
    CHECK_EQ(r.ss.migration.starts, 2);
    r.wait(1.0f);
    CHECK_EQ(r.id(), int(patsgui::kMigrationDone));
}

}  // namespace
}  // namespace tt
