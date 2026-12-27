#pragma once

// The pages of the library update (MigrationService): what moves -A-> Working -> Done | Failed -A-> Working again. B on the first page and on
// the failed page closes it ("Skip"); the next start asks again. It runs in the frame of the first start (FirstRun::startMigration).

#include <memory>

#include "app/settings/MigrationService.h"
#include "app/settings/WizardFlowPage.h"

namespace patsgui {

enum MigrationPageId { kMigrationOffer = 0, kMigrationWorking = 1, kMigrationDone = 2, kMigrationFailed = 3 };

std::unique_ptr<WizardFlowPage> makeMigrationFlow(MigrationService &service);
// Registers every word of the flow (migration.*).
void registerMigrationStrings(ui::Catalog &c);

}  // namespace patsgui
