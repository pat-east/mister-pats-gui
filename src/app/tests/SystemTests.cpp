// Time zone, Backup, Icons, Disc install, Reboot (page ids: src/app/settings/system/*Flow.cpp).

#include "app/settings/system/SystemFlows.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

using K = ui::HintKey;

void expectTone(Rig &r, ui::Tone tone, const char *what) {
    ui::WizardResult *res = r.result();
    CHECK_MSG(res != nullptr, std::string(what) + ": not a Result page (page " + std::to_string(r.id()) + ")");
    if (res) CHECK_MSG(res->tone == tone, std::string(what) + ": wrong tone");
}

// ================================================================================================ Start + Select
TEST(start_and_select_together_ask_to_return_to_the_mister_menu) {
    Rig r;
    patsgui::State state;
    patsgui::attach(state, r.services);
    CHECK(state.leaveMenu.empty());
    patsgui::handle(state, Event::MenuChord);
    CHECK(!state.leaveMenu.empty());
    patsgui::handle(state, Event::Start);               // Start does not answer it
    CHECK(!state.leaveMenu.empty());
    patsgui::handle(state, Event::Back);                // B closes it and leaves everything as it was
    CHECK(state.leaveMenu.empty());
    CHECK(!r.sys().leftToMenu);
    patsgui::handle(state, Event::MenuChord);
    patsgui::handle(state, Event::Confirm);             // A does what Settings > System > Return to MiSTer menu does
    CHECK(state.leaveMenu.empty());
    CHECK(r.sys().leftToMenu);
}

// ================================================================================================ Time zone
enum { kRegion = 0, kCity = 1, kZoneFailed = 2 };

void toEurope(Rig &r) { for (int i = 0; i < 11; ++i) r.press(Event::Down); }   // Europe is the 12th region

TEST(timezone_success) {
    Rig r;
    r.open("system", "system.timezone");
    CHECK_EQ(r.id(), int(kRegion));
    CHECK_EQ(r.hintWord(K::A), std::string("Open"));
    toEurope(r);
    r.keys("a");
    CHECK_EQ(r.id(), int(kCity));
    CHECK_EQ(r.hintWord(K::A), std::string("Choose"));
    r.keys("down,down,a");                         // Berlin
    CHECK(!r.active());
    CHECK_EQ(r.calls("zone.set"), 1);
    CHECK_EQ(r.sys().zone, std::string("Europe/Berlin"));
}

TEST(timezone_back_keeps_the_region_row) {
    Rig r;
    r.open("system", "system.timezone");
    toEurope(r);
    r.keys("a,b");
    CHECK_EQ(r.id(), int(kRegion));
    r.keys("a");                                   // the cursor is still on Europe: its cities again
    CHECK_EQ(r.id(), int(kCity));
    r.keys("b,b");
    CHECK(!r.active());
    CHECK_EQ(r.calls("zone.set"), 0);
}

TEST(timezone_save_fails_then_retry) {
    Rig r;
    r.set("system.zonesave", "fail");
    r.open("system", "system.timezone");
    toEurope(r);
    r.keys("a,down,down,a");
    CHECK_EQ(r.id(), int(kZoneFailed));
    expectTone(r, ui::Tone::Error, "zone save failed");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.set("system.zonesave", "ok");
    r.keys("a");
    CHECK_EQ(r.id(), int(kCity));
    r.keys("a");
    CHECK(!r.active());
    CHECK_EQ(r.calls("zone.set"), 2);
    CHECK_EQ(r.sys().zone, std::string("Europe/Amsterdam"));
}

TEST(timezone_no_list) {
    Rig r;
    r.set("system.zones", "empty");
    r.open("system", "system.timezone");
    CHECK_EQ(r.id(), int(kZoneFailed));
    expectTone(r, ui::Tone::Error, "no zone list");
    CHECK_EQ(r.hintWord(K::AB), std::string("Done"));     // nothing to try again
    r.keys("a");
    CHECK(!r.active());
}

TEST(timezone_empty_region_stays) {
    Rig r;
    r.set("system.zones", "regionempty");
    r.open("system", "system.timezone");
    r.keys("down,down,a");                          // Antarctica
    CHECK_EQ(r.id(), int(kRegion));
    CHECK_EQ(r.stack().size(), size_t(1));
}

TEST(timezone_long_list_offers_the_jump) {
    Rig r;
    r.open("system", "system.timezone");
    r.keys("down,a");                               // America: 46 cities
    CHECK_EQ(r.id(), int(kCity));
    CHECK(r.hasHint(K::Triggers));
    r.keys("lnext,a");
    CHECK(!r.active());
    CHECK(r.sys().zone != "America/Anchorage");     // the jump moved the cursor to the next letter
}

// ================================================================================================ Backup
enum { kBackupWork = 0, kBackupDone = 1, kBackupFailed = 2 };

TEST(backup_success) {
    Rig r;
    r.open("system", "system.backup");
    CHECK_EQ(r.id(), int(kBackupWork));
    CHECK_EQ(r.kind(), ui::WizardPage::Kind::Busy);
    CHECK(!r.hasHint(K::B));                        // it cannot be stopped: no hint
    r.keys("b");                                    // swallowed
    CHECK_EQ(r.id(), int(kBackupWork));
    r.wait(1.5f);
    CHECK_EQ(r.id(), int(kBackupDone));
    expectTone(r, ui::Tone::Done, "backup done");
    CHECK_EQ(r.calls("backup.start"), 1);
    CHECK_EQ(r.calls("backup.ack"), 1);             // the result is acknowledged here, not reported again by the category
    r.keys("a");
    CHECK(!r.active());
    r.wait(1.0f);
    CHECK_EQ(r.calls("backup.ack"), 1);
    CHECK_EQ(r.calls("backup.start"), 1);
}

TEST(backup_failure_and_retry) {
    Rig r;
    r.set("system.backupresult", "fail");
    r.open("system", "system.backup");
    r.wait(1.5f);
    CHECK_EQ(r.id(), int(kBackupFailed));
    expectTone(r, ui::Tone::Error, "backup failed");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.set("system.backupresult", "ok");
    r.keys("a");
    CHECK_EQ(r.id(), int(kBackupWork));
    r.wait(1.5f);
    CHECK_EQ(r.id(), int(kBackupDone));
    CHECK_EQ(r.calls("backup.start"), 2);
    r.keys("b");                                    // B closes a result too
    CHECK(!r.active());
}

TEST(backup_gui_closes_while_running) {
    Rig r;
    r.open("system", "system.backup");
    r.wait(0.3f);
    r.guiCloses();
    CHECK(r.stack().empty());
    CHECK_EQ(r.calls("backup.start"), 1);
}

TEST(clear_cache_asks_the_service_once) {
    Rig r;
    r.open("system", "system.clearcache");
    CHECK(!r.active());
    CHECK_EQ(r.calls("cache.clear"), 1);
}

// ================================================================================================ Icons
enum { kIconsWork = 0, kIconsDone = 1, kIconsFailed = 2 };

TEST(icons_download_success) {
    Rig r;
    r.open("system", "system.icons");
    CHECK_EQ(r.id(), int(kIconsWork));
    CHECK(!r.hasHint(K::B));
    r.wait(1.5f);
    CHECK_EQ(r.id(), int(kIconsDone));
    expectTone(r, ui::Tone::Done, "icons done");
    CHECK_EQ(r.calls("icons.start"), 1);
    r.keys("a");
    CHECK(!r.active());
}

TEST(icons_all_ready) {
    Rig r;
    r.set("system.icons", "ready");
    r.open("system", "system.icons");
    r.wait(0.3f);
    CHECK_EQ(r.id(), int(kIconsDone));
    expectTone(r, ui::Tone::Done, "icons ready");
    r.keys("b");
    CHECK(!r.active());
}

TEST(icons_failure_and_retry) {
    {
        Rig r;
        r.set("system.iconsresult", "fail");
        r.open("system", "system.icons");
        r.wait(1.5f);
        CHECK_EQ(r.id(), int(kIconsFailed));
        expectTone(r, ui::Tone::Error, "icons failed");
        CHECK(r.result() && !r.result()->details.empty());
        CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
        r.set("system.iconsresult", "ok");
        r.keys("a");
        CHECK_EQ(r.id(), int(kIconsWork));
        r.wait(1.5f);
        CHECK_EQ(r.id(), int(kIconsDone));
        CHECK_EQ(r.calls("icons.start"), 2);
    }
    {   // the download cannot even start
        Rig r;
        r.set("system.icons", "startfails");
        r.open("system", "system.icons");
        r.wait(0.3f);
        CHECK_EQ(r.id(), int(kIconsFailed));
        r.keys("b");
        CHECK(!r.active());
    }
}

// ================================================================================================ Disc install
enum { kDiscConfirm = 0, kDiscWork = 1, kDiscResult = 2 };

TEST(discinstall_update_of_an_older_package_uses_the_same_flow) {
    Rig r;
    r.set("system.discpackage", "update");
    CHECK_EQ(r.sys().disc().installedVersion, std::string("0.7.0"));
    CHECK(r.sys().disc().updateAvailable);
    r.open("cores", "system.disccores");
    CHECK_EQ(r.id(), int(kDiscConfirm));
    r.keys("a");
    CHECK_EQ(r.id(), int(kDiscWork));
    CHECK_EQ(r.calls("disc.start"), 1);
}

TEST(discinstall_success) {
    Rig r;
    r.set("system.discpackage", "none");
    r.open("cores", "system.disccores");
    CHECK_EQ(r.id(), int(kDiscConfirm));
    CHECK_EQ(r.hintWord(K::A), std::string("Install"));
    CHECK_EQ(r.hintWord(K::B), std::string("Cancel"));
    CHECK_EQ(r.calls("disc.start"), 0);
    r.keys("a");
    CHECK_EQ(r.id(), int(kDiscWork));
    CHECK_EQ(r.calls("disc.start"), 1);
    CHECK(r.cancellableBusy());
    r.wait(8.0f);
    CHECK_EQ(r.id(), int(kDiscResult));
    expectTone(r, ui::Tone::Done, "disc installed");
    r.keys("a");
    CHECK(!r.active());
    CHECK(r.sys().disc().packageReady);
}

TEST(discinstall_cancel_at_confirm) {
    Rig r;
    r.open("cores", "system.disccores");
    r.keys("b");
    CHECK(!r.active());
    CHECK_EQ(r.calls("disc.start"), 0);
    CHECK_EQ(r.calls("disc.cancel"), 0);
}

TEST(discinstall_cancel_while_downloading) {
    Rig r;
    r.open("cores", "system.disccores");
    r.keys("a,wait0.4");
    CHECK(r.cancellableBusy());
    r.keys("b");
    CHECK_EQ(r.calls("disc.cancel"), 1);
    CHECK_EQ(r.id(), int(kDiscWork));               // "Stopping": the installer winds down first
    CHECK(!r.hasHint(K::B));
    r.keys("b");
    CHECK_EQ(r.calls("disc.cancel"), 1);            // a second B does not cancel again
    r.wait(3.0f);
    CHECK_EQ(r.id(), int(kDiscResult));
    expectTone(r, ui::Tone::Warning, "disc cancelled");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.keys("a");
    CHECK_EQ(r.id(), int(kDiscConfirm));            // Try again: the confirmation
    r.keys("b");
    CHECK(!r.active());
}

TEST(discinstall_cannot_be_stopped_while_installing) {
    Rig r;
    r.open("cores", "system.disccores");
    r.keys("a,wait4.6");                            // the sample installs from its 4th second on
    CHECK_EQ(r.sys().discInstall().state, DiscInstallInfo::State::Installing);
    CHECK_EQ(r.id(), int(kDiscWork));
    CHECK(!r.cancellableBusy());
    CHECK(!r.hasHint(K::B));
    r.keys("b");
    CHECK_EQ(r.calls("disc.cancel"), 0);
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kDiscResult));
}

TEST(discinstall_failure_and_blocked) {
    {
        Rig r;
        r.set("system.installend", "failed");
        r.open("cores", "system.disccores");
        r.keys("a,wait8");
        CHECK_EQ(r.id(), int(kDiscResult));
        expectTone(r, ui::Tone::Error, "disc failed");
        CHECK(r.result() && !r.result()->details.empty());
        CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
        r.set("system.installend", "ready");
        r.keys("a,a,wait8");
        CHECK_EQ(r.id(), int(kDiscResult));
        expectTone(r, ui::Tone::Done, "disc retried");
        CHECK_EQ(r.calls("disc.start"), 2);
    }
    {   // the installer needs attention: opens on its result; nothing to try again
        Rig r;
        r.set("system.discinstall", "blocked");
        r.open("cores", "system.disccores");
        CHECK_EQ(r.id(), int(kDiscResult));
        expectTone(r, ui::Tone::Error, "disc blocked");
        CHECK_EQ(r.hintWord(K::AB), std::string("Done"));
        r.keys("a");
        CHECK(!r.active());
        CHECK_EQ(r.calls("disc.start"), 0);
    }
    {   // a run that ends cancelled without B
        Rig r;
        r.set("system.installend", "cancelled");
        r.open("cores", "system.disccores");
        r.keys("a,wait8");
        expectTone(r, ui::Tone::Warning, "disc cancelled by the service");
    }
}

TEST(discinstall_follows_a_running_install) {
    Rig r;
    r.set("system.discinstall", "downloading");
    r.open("cores", "system.disccores");
    CHECK_EQ(r.id(), int(kDiscWork));
    CHECK_EQ(r.calls("disc.start"), 0);             // opened while it works: follows that run, starts nothing
}

// ================================================================================================ Reboot
enum { kRebootConfirm = 0, kRebootFailed = 1 };

// ================================================================================================ Attract source
TEST(attract_source_starts_on_the_current_choice) {
    Rig r;
    r.open("system", "system.attractsource");
    CHECK(r.active());
    CHECK_EQ(r.hintWord(K::A), std::string("Choose"));
    r.keys("a");                                   // the cursor starts on "All games", the one in use
    CHECK(!r.active());
    CHECK_EQ(r.sys().attractSrc, std::string("all"));
}

TEST(attract_source_choose_favorites_recent_and_a_system) {
    Rig r;
    r.open("system", "system.attractsource");
    r.keys("down,a");
    CHECK_EQ(r.sys().attractSrc, std::string("favorites"));
    r.open("system", "system.attractsource");
    r.keys("down,a");                              // the cursor starts on Favorites: the next row is Recently played
    CHECK_EQ(r.sys().attractSrc, std::string("recent"));
    r.open("system", "system.attractsource");
    r.keys("down,a");                              // the user's first playlist (after Recently played, before the systems)
    CHECK_EQ(r.sys().attractSrc, std::string("playlist:0a1b2c3d"));
    r.open("system", "system.attractsource");
    r.keys("down,down,a");                         // the second playlist, then the first system
    CHECK_EQ(r.sys().attractSrc, std::string("system:Arcade"));
    CHECK_EQ(r.calls("attract.source"), 4);
}

TEST(attract_source_label_names_the_playlist_and_a_deleted_one_reads_as_all_games) {
    Rig r;
    CHECK_EQ(attractSourceLabel("playlist:0a1b2c3d", &r.sys()), std::string("Playlist: Road trip"));
    CHECK_EQ(attractSourceLabel("playlist:ffffffff", &r.sys()), std::string("All games"));   // the playlist is gone: All games plays
    CHECK_EQ(attractSourceLabel("playlist:0a1b2c3d"), std::string("All games"));              // no service to name it
}

TEST(attract_source_back_changes_nothing) {
    Rig r;
    r.open("system", "system.attractsource");
    r.keys("down,down,b");
    CHECK(!r.active());
    CHECK_EQ(r.calls("attract.source"), 0);
    CHECK_EQ(r.sys().attractSrc, std::string("all"));
}

TEST(attract_rows_follow_the_style) {
    MenuState state;
    state.attract = false;
    CHECK(!holds(Cond::AttractOn, state));
    state.attract = true;
    CHECK(holds(Cond::AttractOn, state));
}

// ================================================================================================ Kiosk mode
enum { kKioskNew = 0, kKioskRepeat = 1, kKioskFailed = 2, kKioskOff = 3, kKioskOffFailed = 4 };

// Types a PIN on the number pad. The cursor starts on the 5 of every new pad: rows 7 8 9 / 4 5 6 / 1 2 3 / Delete 0 Done.
void typePin(Rig &r, const std::string &pin) {
    int row = 1, col = 1;
    for (char digit : pin) {
        int wantRow = 1, wantCol = 1;
        if (digit == '0') { wantRow = 3; wantCol = 1; }
        else { const int n = digit - '1'; wantRow = 2 - n / 3; wantCol = n % 3; }
        while (row < wantRow) { r.press(Event::Down); ++row; }
        while (row > wantRow) { r.press(Event::Up); --row; }
        while (col < wantCol) { r.press(Event::Right); ++col; }
        while (col > wantCol) { r.press(Event::Left); --col; }
        r.press(Event::Confirm);
    }
}

TEST(kiosk_turn_on_with_a_new_pin_entered_twice) {
    Rig r;
    r.open("system", "system.kiosk");
    CHECK_EQ(r.id(), int(kKioskNew));
    CHECK(!r.hasHint(K::Y));                       // a number pad has no Space
    typePin(r, "4821");
    r.keys("start");
    CHECK_EQ(r.id(), int(kKioskRepeat));
    CHECK_EQ(r.calls("kiosk.enable"), 0);
    typePin(r, "4821");
    r.keys("start");
    CHECK(!r.active());
    CHECK_EQ(r.calls("kiosk.enable"), 1);
    CHECK(r.sys().kioskOn);
    CHECK_EQ(r.sys().kioskPin, std::string("4821"));
}

// A physical keyboard on the number pad: digits go in, anything else does nothing, Enter (Start) is Done.
TEST(kiosk_a_physical_keyboard_types_the_pin) {
    Rig r;
    r.open("system", "system.kiosk");
    CHECK(r.tab.wantsText());                      // the number pad is open
    for (char c : std::string("48x2-1")) r.press(textEvent(c));
    r.press(Event::X);                             // Backspace: the 1 goes
    r.press(textEvent('1'));
    r.keys("start");                               // Enter
    CHECK_EQ(r.id(), int(kKioskRepeat));
    for (char c : std::string("4821")) r.press(textEvent(c));
    r.keys("start");
    CHECK(!r.active());
    CHECK_EQ(r.sys().kioskPin, std::string("4821"));
}

TEST(kiosk_a_short_pin_is_not_taken) {
    Rig r;
    r.open("system", "system.kiosk");
    typePin(r, "48");
    r.keys("start");
    CHECK_EQ(r.id(), int(kKioskNew));
    CHECK_EQ(r.calls("kiosk.enable"), 0);
}

TEST(kiosk_two_different_pins_stay_on_the_page) {
    Rig r;
    r.open("system", "system.kiosk");
    typePin(r, "4821");
    r.keys("start");
    typePin(r, "4822");
    r.keys("start");
    CHECK_EQ(r.id(), int(kKioskRepeat));
    CHECK_EQ(r.calls("kiosk.enable"), 0);
    r.keys("b");                                   // back to the first entry
    CHECK_EQ(r.id(), int(kKioskNew));
    r.keys("b");
    CHECK(!r.active());
    CHECK(!r.sys().kioskOn);
}

TEST(kiosk_save_fails_then_retry) {
    Rig r;
    r.set("system.kiosksave", "fail");
    r.open("system", "system.kiosk");
    typePin(r, "1234");
    r.keys("start");
    typePin(r, "1234");
    r.keys("start");
    CHECK_EQ(r.id(), int(kKioskFailed));
    expectTone(r, ui::Tone::Error, "kiosk save failed");
    CHECK(!r.sys().kioskOn);
    r.keys("a");                                   // Try again: the first entry
    CHECK_EQ(r.id(), int(kKioskNew));
}

TEST(kiosk_turn_off_asks_once) {
    Rig r;
    r.set("system.kiosk", "on:1234");
    r.open("system", "system.kiosk");
    CHECK_EQ(r.id(), int(kKioskOff));
    CHECK_EQ(r.hintWord(K::A), std::string("Turn off"));
    r.keys("b");
    CHECK(!r.active());
    CHECK(r.sys().kioskOn);
    r.open("system", "system.kiosk");
    r.keys("a");
    CHECK(!r.active());
    CHECK_EQ(r.calls("kiosk.disable"), 1);
    CHECK(!r.sys().kioskOn);
}

TEST(kiosk_turn_off_fails) {
    Rig r;
    r.set("system.kiosk", "on:1234");
    r.set("system.kiosksave", "fail");
    r.open("system", "system.kiosk");
    r.keys("a");
    CHECK_EQ(r.id(), int(kKioskOffFailed));
    expectTone(r, ui::Tone::Error, "kiosk off failed");
    CHECK(r.sys().kioskOn);
}

// The gate: with kiosk mode on, the tab asks for the PIN each time it is shown. Locked hints start with the pad's own (choose a key).
bool askingForPin(Rig &r) {
    const std::vector<ui::Hint> h = r.tab.hints();
    return !h.empty() && h.front().key == ui::HintKey::Dpad;
}

TEST(kiosk_gate_opens_with_the_right_pin_only) {
    Rig r;
    r.set("system.kiosk", "on:4821");
    r.tab.onHide();
    r.tab.onShow();
    CHECK(askingForPin(r));
    typePin(r, "1111");                            // the fourth digit asks the question
    CHECK(askingForPin(r));                        // a wrong PIN: a warning and a clean pad, no lock-out
    typePin(r, "2222");
    CHECK(askingForPin(r));
    typePin(r, "4821");
    CHECK(!askingForPin(r));
    CHECK(!r.tab.hints().empty() && r.tab.hints().front().key == ui::HintKey::UpDown);   // the ordinary first level
}

TEST(kiosk_gate_leaves_with_b_and_the_tab_keys) {
    Rig r;
    r.set("system.kiosk", "on:4821");
    r.tab.onHide();
    r.tab.onShow();
    CHECK(!r.tab.handle(Event::Back));             // the shell goes Home
    CHECK(!r.tab.handle(Event::TabNext));
    CHECK(!r.tab.handle(Event::TabPrev));
    CHECK(askingForPin(r));
    typePin(r, "48");
    r.keys("start");                               // too short: still asking
    CHECK(askingForPin(r));
}

TEST(kiosk_gate_asks_again_after_the_tab_was_left) {
    Rig r;
    r.set("system.kiosk", "on:4821");
    r.tab.onHide();
    r.tab.onShow();
    typePin(r, "4821");
    CHECK(!askingForPin(r));
    r.tab.onHide();
    r.tab.onShow();
    CHECK(askingForPin(r));
}

TEST(kiosk_turned_on_inside_settings_does_not_lock_that_visit) {
    Rig r;
    r.open("system", "system.kiosk");
    typePin(r, "4821");
    r.keys("start");
    typePin(r, "4821");
    r.keys("start");
    CHECK(r.sys().kioskOn);
    CHECK(!askingForPin(r));                       // the owner who turned it on stays in
    r.tab.onHide();
    r.tab.onShow();
    CHECK(askingForPin(r));                        // the next visit asks
}

TEST(kiosk_off_means_no_gate) {
    Rig r;
    r.tab.onHide();
    r.tab.onShow();
    CHECK(!askingForPin(r));
}

TEST(reboot_success) {
    Rig r;
    r.open("system", "system.reboot");
    CHECK_EQ(r.id(), int(kRebootConfirm));
    CHECK_EQ(r.hintWord(K::B), std::string("Cancel"));
    r.keys("a");
    CHECK_EQ(r.calls("reboot"), 1);
    CHECK(r.sys().rebooted);
    CHECK(!r.active());
}

TEST(reboot_cancel) {
    Rig r;
    r.open("system", "system.reboot");
    r.keys("b");
    CHECK(!r.active());
    CHECK_EQ(r.calls("reboot"), 0);
    // Start does not restart: only A confirms
    r.open("system", "system.reboot");
    r.keys("start");
    CHECK_EQ(r.calls("reboot"), 0);
    CHECK(r.active());
}

TEST(reboot_failure) {
    Rig r;
    r.set("system.reboot", "fails");
    r.open("system", "system.reboot");
    r.keys("a");
    CHECK_EQ(r.id(), int(kRebootFailed));
    expectTone(r, ui::Tone::Error, "reboot failed");
    CHECK(r.result() && !r.result()->details.empty());
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.keys("a");
    CHECK_EQ(r.id(), int(kRebootConfirm));
    r.set("system.reboot", "ok");
    r.keys("a");
    CHECK(!r.active());
    CHECK_EQ(r.calls("reboot"), 2);
    CHECK(r.sys().rebooted);
}

}  // namespace
}  // namespace tt
