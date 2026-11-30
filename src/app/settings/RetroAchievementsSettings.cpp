#include "app/settings/RetroAchievementsSettings.h"

#include <algorithm>

#include "app/settings/retroachievements/RaPages.h"
#include "app/settings/system/MainProgramPages.h"

namespace patsgui {
namespace {

using namespace menu;

const char *const kEnabled = "retroachievements.enabled";
const char *const kProgram = "retroachievements.program";
const char *const kAccount = "retroachievements.account";
const char *const kHardcore = "retroachievements.hardcore";
const char *const kApiKey = "retroachievements.apikey";
const char *const kSignOut = "retroachievements.signout";
const char *const kCores = "retroachievements.cores";

const MenuCategory &table() {
    static const MenuCategory category = [] {
        MenuCategory ra{"retroachievements", "RetroAchievements", Cond::Always, {}};
        ra.rows = {
            toggle(kEnabled, "RetroAchievements",
                   "Starts games with the RetroAchievements cores so that your achievements are tracked. It needs a RetroAchievements account and the cores below. Off: games start with the normal cores.",
                   false),
            toggle(kHardcore, "Hardcore mode",
                   "Off (softcore): cheats, save states and rewind stay allowed, and achievements count as softcore points. On (hardcore): cheats and save states are switched off in the cores that can enforce it (NES, SNES, Mega Drive, N64, PlayStation, Master System, Game Boy, GBA, Virtual Boy), and achievements count as hardcore points. It applies from the next game start.",
                   false),
            status(kAccount, "Account",
                   "Sign in with your RetroAchievements user name and password. The password is saved on this MiSTer's SD card as plain text, so use one that you use nowhere else.",
                   "opens the sign-in"),
            action(kSignOut, "Sign out",
                   "Removes the user name and password from this MiSTer. Your achievements stay on RetroAchievements."),
            status(kApiKey, "Web API key",
                   "The key shows your recent games and achievements in the Profile tab and the achievements of a game in its options. You find it on retroachievements.org in your Control Panel (Web API Key). It is not your password. It is saved on this MiSTer's SD card as plain text.",
                   "opens the key entry"),
            status(kCores, "Cores",
                   "The RetroAchievements cores are special builds of the normal cores. Open this to check for them and to install or update them. It needs an internet connection.",
                   "opens the core check"),
            status(kProgram, "MiSTer Main",
                   "RetroAchievements needs the MiSTer Main that can track achievements. Ready means the one that runs now can. If it needs an update, open this to install the newest MiSTer Main (the same as Settings, System, MiSTer Main). A restart is needed afterwards.",
                   "opens the MiSTer Main update"),
        };
        return ra;
    }();
    return category;
}

void strings(ui::Catalog &c) {
    registerTable(c, table());
    c.set("settings.retroachievements.value.signedOut", "Not signed in");
    c.set("settings.retroachievements.value.noCores", "Not installed");
    c.set("settings.retroachievements.hardcore.on", "Hardcore is on: cheats and save states are off in the cores that can enforce it. It applies from the next game start.");
    c.set("settings.retroachievements.hardcore.off", "Hardcore is off (softcore): cheats and save states are allowed. It applies from the next game start.");
    c.set("settings.retroachievements.hardcore.failed", "The setting could not be saved. Nothing was changed.");
    c.set("settings.retroachievements.value.keySet", "Saved");
    c.set("settings.retroachievements.value.keyNone", "Not set");
    c.set("settings.retroachievements.value.cores", "{1} of {2} installed");
    c.set("settings.retroachievements.value.coresOutdated", "{1} of {2} installed, {3} to update");
    c.set("settings.retroachievements.value.programUnknown", "Checking\xE2\x80\xA6");
    c.set("settings.retroachievements.value.programReady", "Ready");
    c.set("settings.retroachievements.value.programRestart", "Restart to use it");
    c.set("settings.retroachievements.value.programMissing", "Needs an update");
    c.set("settings.retroachievements.enabled.needMain",
          "RetroAchievements is on, but the MiSTer Main on this device cannot track achievements. Update it under Settings, System, MiSTer Main.");
    c.set("settings.retroachievements.enabled.needSetup", "RetroAchievements is on. Sign in and install the cores to earn achievements.");
    retroachievements::registerRaPageStrings(c);
}

}  // namespace

std::vector<VisibleRow> RetroAchievementsSettings::rows(const MenuState &state) const {
    std::vector<VisibleRow> rows = visibleRows(table(), state);
    // Sign out only while an account is signed in.
    rows.erase(std::remove_if(rows.begin(), rows.end(),
                              [this](const VisibleRow &r) { return !signedIn_ && std::string(r.row->id) == kSignOut; }),
               rows.end());
    return rows;
}

int RetroAchievementsSettings::current(const std::string &rowId) const {
    RetroAchievementsService *s = service();
    if (s && rowId == kEnabled) return s->enabled() ? 1 : 0;
    if (s && rowId == kHardcore) return s->hardcore() ? 1 : 0;
    return kNoValue;
}

void RetroAchievementsSettings::changed(const std::string &rowId, int value) {
    RetroAchievementsService *s = service();
    if (!s) return;
    if (rowId == kHardcore) {
        std::string error;
        if (!s->setHardcore(value != 0, error)) {
            env().pages.toast(ui::Text::data(ui::Catalog::get().tr("settings.retroachievements.hardcore.failed") + (error.empty() ? std::string() : " (" + error + ")")), 6.0f);
            return;
        }
        env().pages.toast(ui::Text::key(value != 0 ? "settings.retroachievements.hardcore.on" : "settings.retroachievements.hardcore.off"), 6.0f);
        return;
    }
    if (rowId != kEnabled) return;
    s->setEnabled(value != 0);
    // Turning it on without an account or cores works but earns nothing: say so once, in plain words.
    if (value != 0 && s->program().state == RaProgram::State::Missing)
        env().pages.toast(ui::Text::key("settings.retroachievements.enabled.needMain"), 6.0f);
    else if (value != 0 && (!s->account().signedIn || s->coreSummary().installed == 0))
        env().pages.toast(ui::Text::key("settings.retroachievements.enabled.needSetup"), 5.0f);
}

bool RetroAchievementsSettings::activate(const std::string &rowId, PageStack &pages) {
    RetroAchievementsService *s = service();
    if (!s) return rowId == kAccount || rowId == kSignOut || rowId == kCores || rowId == kProgram || rowId == kApiKey;   // handled: nothing to do without a host
    if (rowId == kProgram) {
        if (MainProgramService *m = usable(env().services.mainProgramService)) mainprogram::openMainProgram(*m, pages);
        return true;
    }
    if (rowId == kApiKey) { retroachievements::openApiKey(*s, pages); return true; }
    if (rowId == kAccount) { retroachievements::openSignIn(*s, pages); return true; }
    if (rowId == kSignOut) { retroachievements::openSignOut(*s, pages); return true; }
    if (rowId == kCores) { retroachievements::openCores(*s, pages); return true; }
    return false;
}

// Refreshes the two status texts and the Sign out row from memory (the host keeps its state in memory: no file or
// network access here). Returns true when something visible changed.
bool RetroAchievementsSettings::update(float deltaSeconds) {
    RetroAchievementsService *s = service();
    if (!s) return false;
    s->update(deltaSeconds);

    bool changed = false;
    auto set = [&](const char *key, const std::string &text) {
        std::string &slot = env().state.status[key];
        if (slot != text) { slot = text; changed = true; }
    };

    // The MiSTer Main: looked at once on show and again when an install of it has finished.
    if (MainProgramService *m = usable(env().services.mainProgramService)) {
        const MainProgramState::Phase phase = m->state().phase;
        if (phase != lastMainPhase_ && phase == MainProgramState::Phase::Done) s->refreshProgram();
        lastMainPhase_ = phase;
    }
    switch (s->program().state) {
        case RaProgram::State::Ready: set(kProgram, ui::Catalog::get().tr("settings.retroachievements.value.programReady")); break;
        case RaProgram::State::RestartNeeded: set(kProgram, ui::Catalog::get().tr("settings.retroachievements.value.programRestart")); break;
        case RaProgram::State::Missing: set(kProgram, ui::Catalog::get().tr("settings.retroachievements.value.programMissing")); break;
        case RaProgram::State::Unknown: set(kProgram, ui::Catalog::get().tr("settings.retroachievements.value.programUnknown")); break;
    }

    set(kApiKey, ui::Catalog::get().tr(s->hasApiKey() ? "settings.retroachievements.value.keySet" : "settings.retroachievements.value.keyNone"));

    const RaAccount account = s->account();
    if (signedIn_ != account.signedIn) { signedIn_ = account.signedIn; changed = true; }
    set(kAccount, account.signedIn ? account.user : ui::Text::key("settings.retroachievements.value.signedOut").str());

    const RaCoreSummary cores = s->coreSummary();
    std::string coresText;
    if (cores.installed == 0)
        coresText = ui::Text::key("settings.retroachievements.value.noCores").str();
    else if (cores.outdated > 0)
        coresText = ui::format("settings.retroachievements.value.coresOutdated",
                               {std::to_string(cores.installed), std::to_string(cores.total), std::to_string(cores.outdated)});
    else
        coresText = ui::format("settings.retroachievements.value.cores", {std::to_string(cores.installed), std::to_string(cores.total)});
    set(kCores, coresText);
    return changed;
}

bool RetroAchievementsSettings::openPage(const std::string &pageId, PageStack &pages) {
    RetroAchievementsService *s = service();
    if (!s) return false;
    if (pageId == "signin") { retroachievements::openSignIn(*s, pages); return true; }
    if (pageId == "signout") { retroachievements::openSignOut(*s, pages); return true; }
    if (pageId == "cores") { retroachievements::openCores(*s, pages); return true; }
    return false;
}

void RetroAchievementsSettings::onShow() {
    if (RetroAchievementsService *s = service()) s->refreshProgram();
    update(0.0f);
}

PATSGUI_REGISTER_SETTINGS_CATEGORY(RetroAchievementsSettings, strings);

}  // namespace patsgui
