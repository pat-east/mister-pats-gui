#include "app/Migration.h"
#include "app/PatsGui.h"

#include <algorithm>

#include "app/ArcadeTab.h"
#include "app/DetailView.h"
#include "app/EmptyPages.h"
#include "app/GamingFacts.h"
#include "app/GameOptionsView.h"
#include "app/GamesTab.h"
#include "app/ModalInput.h"
#include "app/PlaylistEditor.h"
#include "app/PreviewSlot.h"
#include "app/Strings.h"
#include "app/SystemsTab.h"
#include "app/settings/SettingsServices.h"
#include "app/settings/DeveloperService.h"
#include "app/settings/RetroAchievementsService.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

const char *kTabKeys[int(Tab::Count)] = {"tab.disc", "tab.home", "tab.favorites", "tab.playlists", "tab.systems",
                                         "tab.arcade", "tab.games", "tab.settings", "tab.profile"};
const char *kTabIcons[int(Tab::Count)] = {"disc", "house", "star", "bookmarks", "controller", "joystick", "grid-3x3-gap", "gear", "person-circle"};

}  // namespace

void registerStrings() {
    ui::Catalog &c = ui::Catalog::get();
    registerSharedStrings(c);
    c.set("nav.disk", "Storage");
    c.set("nav.network.label", "Network");
    c.set("nav.disk.of", "of {1}");
    c.set("nav.disk.ofLow", "of {1} (!)");
    c.set("nav.ethernet", "Ethernet");
    c.set("nav.wifi", "Wi-Fi");
    c.set("nav.offline", "Offline");
    c.set("nav.network.connected", "Network connected");
    c.set("footer.version", "v{1}");
    c.set("footer.cpu", "CPU");
    c.set("footer.updateAvailable", "Update available");
    c.set("footer.ram", "RAM");
    c.set("shell.noTab.title", "Nothing to show here");
    c.set("shell.noTab.why", "This tab has no content in this build.");
    registerFirstRunStrings(c);
    registerMigrationStrings(c);
    DetailView::registerStrings(c);
    registerPlaylistEditorStrings(c);
    GameOptionsView::registerStrings(c);
    registerTabStrings();
}

Assets makeAssets(const ui::Theme &t, ui::ImagePtr logo) {
    Assets a;
    a.logo = std::move(logo);
    const int tabIcon = compactDisplay() ? compactTabIconPx() : t.px(26);   // compact: a real 16 px, the 26 design px would be 11 at 480 lines
    for (int i = 0; i < int(Tab::Count); ++i) a.tabIcons.push_back(ui::makeBootstrapIcon(kTabIcons[i], tabIcon, tabIcon));
    return a;
}

namespace {
void openArcadeStatusOf(State &state);   // below, next to switchTo()
bool refreshTabRow(State &state);        // below, next to switchTo()

InterfaceService *interfaceOf(const State &state) { return usable(state.interface); }

void sound(const State &state, UiSound which) {
    if (InterfaceService *i = interfaceOf(state)) i->playSound(which);
}
}

Tab resolveStartTab(const std::string &startTab, bool gamesVisible, bool arcadeVisible, bool favoritesVisible, bool playlistsVisible) {
    if (startTab == "favorites" && favoritesVisible) return Tab::Favorites;
    if (startTab == "playlists" && playlistsVisible) return Tab::Playlists;
    if (startTab == "systems") return Tab::Systems;
    if (startTab == "games" && gamesVisible) return Tab::Games;
    if (startTab == "arcade" && arcadeVisible) return Tab::Arcade;
    return Tab::Home;
}

void attach(State &state, Services &services) {
    state.views.clear();
    state.interface = services.settings ? services.settings->interfaceService : nullptr;
    state.library = &services.library;
    state.services = &services;
    refreshTabRow(state);
    if (state.useStartTab)
        if (InterfaceService *i = interfaceOf(state))
            state.tab = resolveStartTab(i->startTab(), !state.hidden[int(Tab::Games)], !state.hidden[int(Tab::Arcade)],
                                        !state.hidden[int(Tab::Favorites)], !state.hidden[int(Tab::Playlists)]);
    services.notice = &state.notice;
    services.openArcadeStatus = [&state] { openArcadeStatusOf(state); };
    for (int i = 0; i < int(Tab::Count); ++i) {
        const TabFactory &factory = tabFactory(Tab(i));
        state.views.push_back(factory ? factory(services) : nullptr);
    }
    if (TabView *view = state.views[size_t(state.tab)].get()) view->onShow();
}

namespace {
TabView *activeView(const State &state) {
    return size_t(state.tab) < state.views.size() ? state.views[size_t(state.tab)].get() : nullptr;
}

// The toast is not shown, and its time does not run, while a dialog is open or a hold hint takes the help line.
bool toastSuppressed(const State &state) {
    const TabView *view = activeView(state);
    return state.firstRun.active() || !state.leaveMenu.empty() || (view && view->dialogOpen()) || state.favoriteHold > 0.0f || state.removeHold > 0.0f;
}
}  // namespace

namespace {
// The launch sound (Classic: App::run, when a core was started): once, when this GUI owns the sounds. Hosted by
// Classic's App it is App that plays it, so nothing plays twice.
void playLaunchSound(State &state) {
    if (!state.ownsSounds || state.launchSoundPlayed || !state.library || !state.library->standingDown()) return;
    state.launchSoundPlayed = true;
    sound(state, UiSound::GameLaunch);
}
}  // namespace

bool startFirstRun(State &state) {
    return state.services && state.firstRun.start(*state.services);
}

bool startMigration(State &state) {
    return state.services && state.firstRun.startMigration(*state.services);
}

bool firstRunActive(const State &state) { return state.firstRun.active(); }

bool update(State &state, float deltaSeconds) {
    playLaunchSound(state);   // a disc start finishes in the library's update, not in an event
    bool redraw = refreshTabRow(state);
    if (gamingfacts::changed()) redraw = true;
    for (auto &view : state.views)
        if (view && view->update(deltaSeconds)) redraw = true;
    const bool firstRun = state.firstRun.active();
    if (firstRun && state.firstRun.update(deltaSeconds)) redraw = true;
    if (firstRun && !state.firstRun.active()) redraw = true;   // it ended in this frame: the shell is back
    if (state.notice.get().update(deltaSeconds, toastSuppressed(state))) redraw = true;
    // A tab that needs the user (the update restart prompt) is shown wherever the user is (Classic: App::update selectTab);
    // not while the first start is open (the tabs are locked).
    for (size_t i = 0; i < state.views.size() && !state.firstRun.active(); ++i) {
        if (!state.views[i] || int(i) == int(state.tab) || !state.views[i]->wantsAttention()) continue;
        if (size_t(state.tab) < state.views.size() && state.views[size_t(state.tab)]) state.views[size_t(state.tab)]->onHide();
        state.tab = Tab(i);
        state.views[i]->onShow();
        state.backTo = Tab::Count;
        sound(state, UiSound::TabChange);
        redraw = true;
        break;
    }
    return redraw;
}

std::string favoriteKey(const State &state) {
    if (state.firstRun.active()) return std::string();   // nothing underneath reacts
    const TabView *view = activeView(state);
    return view ? view->favoriteKey() : std::string();
}

bool wantsText(const State &state) {
    if (state.firstRun.active()) return false;
    const TabView *view = activeView(state);
    return view && view->wantsText();
}

std::string removeKey(const State &state) {
    if (state.firstRun.active()) return std::string();
    const TabView *view = activeView(state);
    return view ? view->removeKey() : std::string();
}

namespace {

// The Games tab was opened from Systems and the user leaves it in another way than Back: it shows all
// games again the next time.
void forgetBackTarget(State &state) {
    if (state.backTo == Tab::Count) return;
    const bool fromSystems = state.backTo == Tab::Systems;
    state.backTo = Tab::Count;
    state.backSystem.clear();
    if (!fromSystems) return;
    if (auto *games = dynamic_cast<GamesTab *>(state.views[size_t(Tab::Games)].get())) games->openSystem(SystemId());
}

}  // namespace

namespace {

// Changes the active tab: the one left is told (onHide), the one reached too (onShow).
void switchTo(State &state, Tab to) {
    if (to == state.tab) return;
    if (TabView *old = activeView(state)) old->onHide();
    state.tab = to;
    if (TabView *now = activeView(state)) now->onShow();
    sound(state, UiSound::TabChange);   // Classic: App::selectTab, gated by Menu sounds; not played at start (attach)
}

// Classic's App::visibleTabs() and arcadeTabShown(), read from the Interface service and the Library every frame (the
// Disc tab only while a drive and the Disc package are there). A tab that just vanished while it was the current one
// gives way to Home (App::toggleGamesTab/toggleArcadeTab, reloadLibrary, the Disc check in App::run); a hidden tab that
// is shown anyway (the Arcade status opened from Settings) stays until the user leaves it.
bool refreshTabRow(State &state) {
    InterfaceService *i = interfaceOf(state);
    // The Profile tab (0.9.1): only while RetroAchievements is on and an account is signed in.
    RetroAchievementsService *ra = state.services && state.services->settings ? usable(state.services->settings->retroAchievementsService) : nullptr;
    // Favorites: the setting. Playlists (owner 2026-12-10): the setting AND at least one playlist of the user.
    const Tab tabs[6] = {Tab::Games, Tab::Arcade, Tab::Disc, Tab::Profile, Tab::Favorites, Tab::Playlists};
    bool nowHidden[6];
    nowHidden[0] = i && !i->gamesTabVisible();
    nowHidden[1] = i && !i->arcadeTabVisible();
    nowHidden[2] = state.library && !state.library->discTabAvailable();
    nowHidden[3] = !(ra && ra->enabled() && ra->account().signedIn);
    nowHidden[4] = i && !i->favoritesTabVisible();
    nowHidden[5] = !(i ? i->playlistsTabVisible() : true) || !(state.library && state.library->hasUserPlaylists());
    bool changed = false;
    for (int k = 0; k < 6; ++k) {
        const bool wasHidden = state.hidden[int(tabs[k])];
        state.hidden[int(tabs[k])] = nowHidden[k];
        if (wasHidden == nowHidden[k]) continue;
        changed = true;
        if (nowHidden[k] && state.tab == tabs[k] && state.backTo == Tab::Count && !state.views.empty()) switchTo(state, Tab::Home);
    }
    return changed;
}

// Settings > Library > Arcade game status (Classic: App::openArcadeGames()): the Arcade tab's status screen, which
// starts the check of the games (the user asked for it).
void openArcadeStatusOf(State &state) {
    auto *arcade = dynamic_cast<ArcadeTab *>(state.views[size_t(Tab::Arcade)].get());
    if (!arcade) return;
    switchTo(state, Tab::Arcade);
    state.backTo = Tab::Settings;   // closing the status screen returns to Settings (offerToView, highlightedTab)
    arcade->openStatus();
}

}  // namespace

namespace {

// Offers the event to the active tab; true when the tab used it. After a used event the shell does what the tab
// asked of it (Systems asked to open a system: the Games tab shows it; the Arcade status screen opened from Settings
// was closed: back to Settings, as in Classic where it is a Settings sub-screen).
bool offerToView(State &state, Event event) {
    TabView *view = activeView(state);
    if (!view || !view->handle(event)) return false;
    if (state.tab == Tab::Systems) {
        auto *systems = dynamic_cast<SystemsTab *>(view);
        auto *games = dynamic_cast<GamesTab *>(state.views[size_t(Tab::Games)].get());
        const SystemId wanted = systems ? systems->takeOpenRequest() : SystemId();
        if (games && !wanted.empty()) {
            games->openSystem(wanted);
            state.backTo = Tab::Systems;
            state.backSystem = wanted;
            switchTo(state, Tab::Games);
        }
    }
    if (state.tab == Tab::Arcade && state.backTo == Tab::Settings) {
        auto *arcade = dynamic_cast<ArcadeTab *>(view);
        if (arcade && !arcade->statusOpen()) {
            state.backTo = Tab::Count;
            switchTo(state, Tab::Settings);
        }
    }
    return true;
}

}  // namespace

std::vector<Tab> visibleTabs(const State &state) {
    std::vector<Tab> out;
    if (!state.hidden[int(Tab::Profile)]) out.push_back(Tab::Profile);   // first in the order, drawn far left apart from the row
    for (int i = 0; i < int(Tab::Count); ++i)
        if (i != int(Tab::Profile) && !state.hidden[i]) out.push_back(Tab(i));
    return out;
}

Tab highlightedTab(const State &state) {
    if (state.tab == Tab::Arcade && state.backTo == Tab::Settings) return Tab::Settings;   // the status opened from Settings
    // The list opened from Consoles is a screen of the Systems tab in Classic: Systems stays highlighted (also when the Games
    // tab is shown in the row), so LB/RB go on from Systems.
    if (state.tab == Tab::Games && state.backTo != Tab::Count) return state.backTo;
    if (!state.hidden[int(state.tab)]) return state.tab;
    return state.tab == Tab::Arcade ? Tab::Settings : Tab::Home;                        // the status opened from Settings
}

void playStartSound(State &state) {
    if (state.ownsSounds) sound(state, UiSound::Start);
}

bool handle(State &state, Event event) {
    // The first start owns every event (it is a modal flow over the shell); the shell never closes from it.
    if (state.firstRun.active()) {
        state.firstRun.handle(event);
        return false;
    }
    // Start + Select together: the question "Return to MiSTer menu?". Not over a dialog or a flow of a tab, and not twice.
    if (!state.leaveMenu.empty()) {
        ui::ModalEvent me;
        if (toModalEvent(event, me, false) && state.leaveMenu.handle(me) == ui::ModalResult::Confirmed) {
            if (state.services && state.services->settings && state.services->settings->systemService)
                state.services->settings->systemService->returnToMisterMenu();
        }
        return false;
    }
    if (event == Event::MenuChord) {
        const TabView *view = activeView(state);
        if (!(view && view->locked())) {
            state.leaveMenu.push(ui::Modal::confirm(ui::Text::key("leave.title"), ui::Text::key("leave.body")).andText(ui::Text::key("leave.body2")).withIcon(ui::IconId::Alert, ui::Tone::Action));
            if (state.ownsSounds) sound(state, UiSound::Navigation);
        }
        return false;
    }
    // Classic (App::dispatch): the navigation sound comes first, before anything is routed, for the six movement actions.
    if (state.ownsSounds && (event == Event::Up || event == Event::Down || event == Event::Left || event == Event::Right ||
                             event == Event::LetterPrev || event == Event::LetterNext))
        sound(state, UiSound::Navigation);
    // Classic (App::dispatch): Start acts as A everywhere except where a screen keeps it for itself (a keyboard, the
    // search). So the tab is offered Start first; when it does not use it, Start is a Confirm.
    if (event == Event::Start) {
        if (offerToView(state, Event::Start)) return false;
        event = Event::Confirm;
    }
    if (offerToView(state, event)) return false;
    switch (event) {
        case Event::TabPrev:
        case Event::TabNext: {   // Classic: over the tabs of the row, with wrap, from the highlighted one
            const std::vector<Tab> row = visibleTabs(state);
            const int count = int(row.size());
            const int at = int(std::find(row.begin(), row.end(), highlightedTab(state)) - row.begin());
            forgetBackTarget(state);
            switchTo(state, row[size_t((at + (event == Event::TabNext ? 1 : count - 1)) % count)]);
            break;
        }
        case Event::Profile:   // the Home (Guide) button: the Profile tab, while it is shown
            if (!state.hidden[int(Tab::Profile)]) { forgetBackTarget(state); switchTo(state, Tab::Profile); }
            break;
        case Event::Back:
            // Back in the Games tab, opened from a system: return to the Systems tab on that system.
            if (state.tab == Tab::Games && state.backTo == Tab::Systems) {
                const SystemId system = state.backSystem;
                forgetBackTarget(state);
                if (auto *systems = dynamic_cast<SystemsTab *>(state.views[size_t(Tab::Systems)].get()))
                    systems->focusSystem(system);
                switchTo(state, Tab::Systems);
                break;
            }
            // The Arcade game status opened from Settings while the Arcade tab is hidden: Back returns to Settings.
            if (state.tab == Tab::Arcade && state.hidden[int(Tab::Arcade)]) {
                forgetBackTarget(state);
                switchTo(state, Tab::Settings);
                break;
            }
            // Classic (App.cpp, Back): on any other tab Back selects Home. On Home it does nothing: the new GUI is
            // the standard interface and is not left with B (decision of the owner; Classic is `--classic`).
            if (state.tab != Tab::Home) {
                forgetBackTarget(state);
                switchTo(state, Tab::Home);
            }
            break;
        default: {
            int n;   // a number key or an F key of a physical keyboard: the n-th tab of the row that is shown (none beyond the last)
            if (isTabNumberEvent(event, n)) {
                const std::vector<Tab> row = visibleTabs(state);
                if (n <= int(row.size())) { forgetBackTarget(state); switchTo(state, row[size_t(n - 1)]); }
            }
            break;
        }
    }
    return false;
}

ui::ShellSpec shellFor(const State &state, const SystemValues &values, const Assets &assets) {
    ui::ShellSpec spec;
    const Tab highlighted = highlightedTab(state);
    for (int i = 0; i < int(Tab::Count); ++i) {
        if (i == int(Tab::Profile)) continue;   // drawn apart, far left (below)
        if (state.hidden[i]) continue;   // Classic: the tab row has only the visible tabs
        ui::TabSpec ts;
        ts.label = ui::Text::key(kTabKeys[i]);
        if (size_t(i) < assets.tabIcons.size()) ts.icon = assets.tabIcons[size_t(i)];
        if (Tab(i) == highlighted) spec.activeTab = int(spec.tabs.size());
        spec.tabs.push_back(ts);
    }
    spec.tabDisplay = state.compact ? ui::TabDisplay::Icons : state.tabDisplay;
    spec.leadIconOnly = state.compact;
    spec.tabIconPx = state.compact ? compactTabIconPx() : 0;
    if (!state.hidden[int(Tab::Profile)]) {
        spec.hasLeadTab = true;
        // The tab is named after the signed-in user (the name is what the owner wants to see up there); "Profile" only when it is not known.
        RetroAchievementsService *ra = state.services && state.services->settings ? usable(state.services->settings->retroAchievementsService) : nullptr;
        const std::string user = ra ? ra->account().user : std::string();
        spec.leadTab.label = user.empty() ? ui::Text::key(kTabKeys[int(Tab::Profile)]) : ui::Text::data(user);
        if (size_t(Tab::Profile) < assets.tabIcons.size()) spec.leadTab.icon = assets.tabIcons[size_t(Tab::Profile)];
        // The RetroAchievements avatar replaces the person symbol once it is on the card (the Profile answer names it).
        if (ra && !state.compact) {   // compact display: the standard icon; a scaled avatar of 22 px is mush
            const std::string pic = ra->profile().userPic;
            if (!pic.empty()) spec.leadTab.picture = ra->image(pic);
        }
        spec.leadActive = highlighted == Tab::Profile;
        if (spec.leadActive) spec.activeTab = -1;   // no tab of the row is the active one
    }

    // Top right: the time over the date (0.9.1: the clock moved here from the top left, where the Profile tab sits).
    ui::NavItemSpec clock;
    clock.primary = ui::Text::data(values.clock);
    if (!state.compact) clock.secondary = ui::Text::data(values.date);   // compact: the time only
    clock.isClock = true;
    clock.priority = 10;
    if (!state.compact) spec.right.push_back(clock);   // compact: the time is in the footer, above the version

    // Bottom right (0.9.1, a small grid; docs/DESIGN.md): "Storage" then one item per volume (name, a mini bar, the percent; a nearly full
    // volume is orange and ends in "(!)", Classic's warning), and "Network" then the symbol (Ethernet or Wi-Fi) and the address, then the version far right.
    {
        ui::FooterTextSpec label;
        label.text = ui::Text::key("nav.disk");
        label.label = true;
        label.line = 0;
        spec.footer.push_back(label);
        for (const DiskVolume &v : values.disks) {
            ui::FooterTextSpec f;
            f.text = ui::Text::data(v.name);
            if (!state.compact) f.bar = std::max(0, std::min(100, v.percentUsed)) / 100.0f;   // compact: name and percent, no bar
            f.value = ui::Text::data(std::to_string(v.percentUsed) + "%" + (v.low ? " (!)" : ""));
            f.tone = v.low ? ui::Tone::Warning : ui::Tone::Neutral;
            f.line = 0;
            spec.footer.push_back(f);
        }
        if (state.compact) {   // the time at the right end of the upper line, over the version
            ui::FooterTextSpec c;
            c.text = ui::Text::data(values.clock);
            c.line = 0;
            c.atEnd = true;
            spec.footer.push_back(c);
        }
    }
    {
        ui::FooterTextSpec label;
        label.text = ui::Text::key("nav.network.label");
        label.label = true;
        label.line = 1;
        spec.footer.push_back(label);
        ui::FooterTextSpec net;
        net.line = 1;
        // The link is the symbol (Ethernet or Wi-Fi) and the address; "Offline" alone, in the warning colour, without a link.
        switch (values.link) {
            case NetworkLink::Ethernet:
                net.text = ui::Text::data(values.address);   // the symbol says Ethernet; no word needed
                net.icon = ui::IconId::Network;
                net.tone = ui::Tone::Done;
                break;
            case NetworkLink::Wifi:
                net.text = ui::Text::data(values.address);   // the symbol says Wi-Fi; no word needed
                net.icon = ui::IconId::Wifi;
                net.tone = ui::Tone::Done;
                break;
            case NetworkLink::Offline:
                net.text = ui::Text::key("nav.offline");
                net.icon = ui::IconId::Alert;
                net.tone = ui::Tone::Warning;
                break;
        }
        spec.footer.push_back(net);
    }

    const TabView *view = activeView(state);
    if (!state.leaveMenu.empty()) {
        for (const ui::Hint &h : state.leaveMenu.hints()) spec.help.push_back(h);
        spec.tabsLocked = true;
        view = nullptr;
    } else if (state.firstRun.active()) {
        for (const ui::Hint &h : state.firstRun.hints()) spec.help.push_back(h);   // the flow's own hints are the whole help
        spec.tabsLocked = true;
        view = nullptr;
    }
    if (view)
        for (const ui::Hint &h : view->hints()) spec.help.push_back(h);
    if (state.compact) {
        // Compact display: no hints while browsing (CRT.md, owner 2026-12-12); a flow (a wizard, a dialog, the first run) shows its own
        // keys, A, B and Start included.
        const bool inFlow = state.firstRun.active() || !state.leaveMenu.empty() || (view && view->locked());
        if (!inFlow) spec.help.clear();
        if (view && view->locked()) spec.tabsLocked = true;
    } else if (state.firstRun.active() || !state.leaveMenu.empty()) {
        // no shell hints: see above
    } else if (view && view->locked()) {
        spec.tabsLocked = true;   // an overlay is open: its own hints are the whole help
    } else {
        spec.help.push_back(ui::hint(ui::HintKey::Shoulders, "hint.changeTab", true));
        // A tab that names its own B action (e.g. "Back to Systems") replaces the shell's "Back".
        bool tabNamesB = false;
        if (view)
            for (const ui::Hint &h : view->hints())
                if (h.key == ui::HintKey::B && !h.hold) tabNamesB = true;
        // B goes back to Home from every other tab (Classic); on Home it does nothing, so no hint is shown there.
        if (!tabNamesB && state.tab != Tab::Home) spec.help.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
    }
    // A hold in progress takes over the help line (the active tab's own hold hint for that button, else
    // the generic one) so the bar is visible whatever else the help contained.
    auto holdHint = [&](ui::HintKey key, const ui::Hint &fallback) {
        if (view)
            for (const ui::Hint &h : view->hints())
                if (h.hold && h.key == key) return h;
        return fallback;
    };
    if (state.favoriteHold > 0.0f) {
        spec.hold.active = true;
        spec.hold.hint = holdHint(ui::HintKey::X, holdFavoriteHint());
        spec.hold.progress = state.favoriteHold;
    } else if (state.removeHold > 0.0f) {
        spec.hold.active = true;
        spec.hold.hint = holdHint(ui::HintKey::B, holdRemoveHint());
        spec.hold.progress = state.removeHold;
    }
    if (values.cpuPercent >= 0) {   // developer mode: processor load and memory in use, one over the other at the left of the footer block
        ui::FooterTextSpec cpu;
        cpu.text = ui::Text::key("footer.cpu");
        cpu.bar = std::min(100, values.cpuPercent) / 100.0f;
        cpu.value = ui::Text::data(std::to_string(values.cpuPercent) + "%");
        cpu.tone = values.cpuPercent >= 90 ? ui::Tone::Warning : ui::Tone::Neutral;
        cpu.valueSample = ui::Text::data("100%");   // reserved, so the footer does not jump between "1%" and "99%"
        cpu.line = 0;   // CPU over RAM, at the left edge of the footer block: one column, the bars line up
        cpu.leading = true;
        cpu.spaceBefore = 44;
        spec.footer.push_back(cpu);
    }
    if (values.ramPercent >= 0) {
        ui::FooterTextSpec ram;
        ram.text = ui::Text::key("footer.ram");
        ram.bar = std::min(100, values.ramPercent) / 100.0f;
        ram.value = ui::Text::data(std::to_string(values.ramUsedMb) + " MB");
        ram.tone = values.ramPercent >= 90 ? ui::Tone::Warning : ui::Tone::Neutral;
        ram.valueSample = ui::Text::data("8888 MB");
        ram.line = 1;
        ram.leading = true;
        ram.spaceBefore = 44;
        spec.footer.push_back(ram);
    }
    ui::FooterTextSpec version;
    version.text = ui::Text::data(ui::format("footer.version", {values.version}));
    version.line = 1;
    version.tier = ui::TextTier::Faint;
    version.spaceBefore = 44;   // apart from the network: another group
    spec.footer.push_back(version);
    for (const auto &v : state.views) {   // a note from a tab, shown on every tab (an update is available)
        if (!v) continue;
        const ui::Text note = v->footerNote();
        if (note.empty()) continue;
        ui::FooterTextSpec n;
        n.text = note;
        n.tone = ui::Tone::Action;
        n.line = 1;
        n.overlayText = ui::Text::key("footer.updateAvailable");   // the 240 line screen: no bar, this over the content
        spec.footer.push_back(n);
    }
    return spec;
}

void drawTab(ui::Painter &p, const ui::Theme &t, State &state, const ui::Rect &content) {
    const DeveloperService *developer = state.services && state.services->settings ? state.services->settings->developerService : nullptr;
    gamingfacts::beginFrame(developer && developer->developerMode());   // drawOverlays() ends the frame
    if (TabView *view = activeView(state)) view->draw(p, t, content);
    else ui::drawEmptyPage(p, t, content, emptyPage("shell.noTab.title", "shell.noTab.why"));   // a tab nobody registered
    state.firstRun.draw(p, t, content);   // the first start, over the tab (it dims the whole screen itself)
    state.leaveMenu.draw(p, t, content);
}

bool redrawPreview(State &state, ui::Painter &p, const ui::Theme &t, ui::Rect &damage) {
    TabView *view = activeView(state);
    if (state.firstRun.active() || !state.leaveMenu.empty() || !view || !view->redrawPreview(p, t, damage)) return false;
    // A toast over the repainted picture would have to be drawn again on top of it: a full redraw does that.
    const ui::Toast &toast = state.notice.get();
    return !(toast.visible() && !toast.rect(p, t, p.bounds()).intersect(damage).empty());
}

void drawOverlays(ui::Painter &p, const ui::Theme &t, State &state, const ui::ShellSpec &spec) {
    gamingfacts::endFrame();   // the tab, with its dialogs, is drawn
    const TabView *view = activeView(state);
    if (state.leaveMenu.empty() && !state.firstRun.active()) ui::drawShellOverlayNote(p, t, spec);
    if (!toastSuppressed(state)) state.notice.get().draw(p, t, p.bounds());   // over the page, never over a dialog
    if (state.leaveMenu.empty() && !state.firstRun.active() && (!view || !view->locked())) return;
    // A dialog dims the screen; the help bar stays readable above it and shows the dialog's own help.
    const ui::Rect all = p.bounds();
    p.pushClip({0, all.h - t.bottomBarHeight(), all.w, t.bottomBarHeight()});
    ui::drawPage(p, t, all);
    ui::drawShellBottomBar(p, t, spec);
    p.popClip();
}

}  // namespace patsgui
