#include "bridge/settings/AppDeveloperSettings.h"

#include <cstdio>
#include <unistd.h>

#include "Storage.h"

namespace {
// Developer mode is on while this file exists. Written once, when the Konami code is entered; read once at start.
constexpr const char *kMarker = storage::kDeveloperModeFile;
}  // namespace

AppDeveloperSettings::AppDeveloperSettings(const AdapterEnv &env) : env_(env), developerMode_(!env.context.settingsHost.captureMode && access(kMarker, F_OK) == 0),
      useSqlite_(access(storage::kSqliteSwitchFile, F_OK) == 0) {}

void AppDeveloperSettings::enableDeveloperMode() {
    if (developerMode_) return;
    if (FILE *f = std::fopen(kMarker, "w")) {
        std::fputs("1\n", f);
        std::fclose(f);
    }
    developerMode_ = true;   // on for this run even when the card is read-only; it then does not survive a restart
    if (useSqlite_ && !storage::useSqlite()) storage::markFilesNewer();   // the switch counts again
    if (env_.invalidate) env_.invalidate();
}

void AppDeveloperSettings::disableDeveloperMode() {
    if (!developerMode_) return;
    unlink(kMarker);   // a card that cannot be written keeps the file: the mode is then back on at the next start
    developerMode_ = false;
    if (env_.invalidate) env_.invalidate();
}

void AppDeveloperSettings::setUseSqlite(bool on) {
    if (on) {
        FILE *f = std::fopen(storage::kSqliteSwitchFile, "w");
        if (!f) return;   // the row keeps showing what the card holds
        std::fputs("1\n", f);
        std::fclose(f);
        if (!storage::useSqlite()) storage::markFilesNewer();
    } else {
        unlink(storage::kSqliteSwitchFile);
    }
    useSqlite_ = access(storage::kSqliteSwitchFile, F_OK) == 0;
    if (env_.invalidate) env_.invalidate();
}

// available() when the host has the Wireframes hook; Classic has no build flag (Developer is unconditional), so
// developmentBuild() is always true.

bool AppDeveloperSettings::available() const { return bool(env_.context.settingsHost.openWireframes); }
bool AppDeveloperSettings::developmentBuild() const { return true; }
void AppDeveloperSettings::openWireframes() {
    if (env_.context.settingsHost.openWireframes) env_.context.settingsHost.openWireframes();
}
