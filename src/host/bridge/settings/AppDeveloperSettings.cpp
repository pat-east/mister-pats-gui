#include "bridge/settings/AppDeveloperSettings.h"

#include <cstdio>
#include <unistd.h>

#include "Paths.h"

namespace {
// Developer mode is on while this file exists. Written once, when the Konami code is entered; read once at start.
constexpr const char *kMarker = MISTER_PAT_ROOT "/developer-mode";
}  // namespace

AppDeveloperSettings::AppDeveloperSettings(const AdapterEnv &env) : env_(env), developerMode_(!env.context.settingsHost.captureMode && access(kMarker, F_OK) == 0) {}

void AppDeveloperSettings::enableDeveloperMode() {
    if (developerMode_) return;
    if (FILE *f = std::fopen(kMarker, "w")) {
        std::fputs("1\n", f);
        std::fclose(f);
    }
    developerMode_ = true;   // on for this run even when the card is read-only; it then does not survive a restart
    if (env_.invalidate) env_.invalidate();
}

void AppDeveloperSettings::disableDeveloperMode() {
    if (!developerMode_) return;
    unlink(kMarker);   // a card that cannot be written keeps the file: the mode is then back on at the next start
    developerMode_ = false;
    if (env_.invalidate) env_.invalidate();
}

// available() when the host has the Wireframes hook; Classic has no build flag (Developer is unconditional), so
// developmentBuild() is always true.

bool AppDeveloperSettings::available() const { return bool(env_.context.settingsHost.openWireframes); }
bool AppDeveloperSettings::developmentBuild() const { return true; }
void AppDeveloperSettings::openWireframes() {
    if (env_.context.settingsHost.openWireframes) env_.context.settingsHost.openWireframes();
}
