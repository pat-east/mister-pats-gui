#pragma once

// The services seam of the Settings tab. One abstract interface per category (each in its own header, owned by
// that category's agent); this aggregate only holds pointers to them. A null pointer, or a service whose
// available() is false, means the host cannot do that yet: the category then behaves as the plain first level
// (values in memory, A does nothing) and never crashes.
//
// The host (src/host/bridge/settings/, PatsGuiScreen) creates the adapters and fills the aggregate; the host runner of the
// framework (src/app/host) fills it with the sample services (SampleSettingsServices.h). Adding a method to an
// interface changes that interface's header, its sample and its adapter, never this file.

#include "app/settings/AccessibilityService.h"
#include "app/settings/ControllersService.h"
#include "app/settings/DeveloperService.h"
#include "app/settings/ExtraGamesService.h"
#include "app/settings/InterfaceService.h"
#include "app/settings/LibraryService.h"
#include "app/settings/MainProgramService.h"
#include "app/settings/MigrationService.h"
#include "app/settings/MisterService.h"
#include "app/settings/OnboardingService.h"
#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SystemService.h"
#include "app/settings/UpdatesService.h"

namespace patsgui {

struct SettingsServices {
    LibraryService *libraryService = nullptr;
    ControllersService *controllersService = nullptr;
    InterfaceService *interfaceService = nullptr;
    AccessibilityService *accessibilityService = nullptr;
    UpdatesService *updatesService = nullptr;
    SystemService *systemService = nullptr;
    DeveloperService *developerService = nullptr;
    MainProgramService *mainProgramService = nullptr;   // 0.9.1: System -> MiSTer Main
    RetroAchievementsService *retroAchievementsService = nullptr;   // 0.9.1: no Classic counterpart
    MisterService *misterService = nullptr;   // Settings -> MiSTer (MiSTer.ini)
    ExtraGamesService *extraGamesService = nullptr;   // 0.9.6: Library -> Extra games
    OnboardingService *onboardingService = nullptr;   // the first-start flow (src/app/FirstRun.cpp), not a Settings category
    MigrationService *migrationService = nullptr;     // the library update (src/app/Migration.cpp)
};

// Null-safe access: the service when it exists and is available, else nullptr.
template <class S>
inline S *usable(S *service) { return service && service->available() ? service : nullptr; }

}  // namespace patsgui
