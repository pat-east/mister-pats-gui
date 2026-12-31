// Settings > MiSTer: the display wizard, All settings, review and save, the keep-or-undo check (page ids: src/app/settings/mister/*.cpp).

#include "app/settings/mister/MisterPages.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

using K = ui::HintKey;

SampleMisterService &mis(Rig &r) { return r.ss.mister; }

bool saved(Rig &r, const char *key, const char *value) {
    for (const SettingChange &c : mis(r).lastSaved)
        if (c.key == key) return !c.unset && c.value == value;
    return false;
}
bool unsetSaved(Rig &r, const char *key) {
    for (const SettingChange &c : mis(r).lastSaved)
        if (c.key == key) return c.unset;
    return false;
}

TEST(mister_first_level_opens_wizard) {
    Rig r;
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    CHECK(r.active());
    CHECK(r.flow() != nullptr);
    r.draw();
}

TEST(mister_wizard_hdmi_full_hd_saves) {
    Rig r;
    mis(r).file["video_mode"] = "6";   // the cursor starts on the current screen (CRT 480p); Full HD is one up
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("up,a");                       // first screen: Full HD
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");   // take the first answer everywhere
    CHECK_EQ(r.id(), 100);             // review page
    r.keys("a");                       // save
    CHECK_EQ(mis(r).saves, 1);
    CHECK(saved(r, "video_mode", "8"));
    CHECK(mis(r).restarts == 0);
    r.keys("a");                       // restart now
    CHECK_EQ(mis(r).restarts, 1);
}

TEST(mister_wizard_crt240_sets_custom_mode) {
    Rig r;
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("down,down,a");             // CRT 240p
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    CHECK_EQ(r.id(), 100);
    r.keys("a");
    CHECK_EQ(mis(r).saves, 1);
    CHECK(saved(r, "vga_scaler", "1"));
    CHECK(saved(r, "video_mode", "640,16,64,80,240,4,3,15,12587"));
}

TEST(mister_wizard_component_asks_for_sync_on_green) {
    Rig r;
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("down,down,a");             // CRT 240p; the output list starts on Composite
    r.keys("down,down,a");             // Component (YPbPr): RGB, VGA, Composite, S-Video, Component
    CHECK_EQ(r.id(), 7);               // the sync page
    r.keys("up,a");                    // sync on the green wire (the cursor starts on what the file has now: separate)
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    CHECK_EQ(r.id(), 100);
    r.keys("a");
    CHECK(saved(r, "vga_mode", "ypbpr"));
    CHECK(saved(r, "vga_sog", "1"));
}

TEST(mister_wizard_vga_monitor_has_separate_sync) {
    Rig r;
    mis(r).file["composite_sync"] = "1";
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("down,down,a");             // CRT 240p
    r.keys("up,a");                    // VGA monitor
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    CHECK_EQ(r.id(), 100);
    r.keys("a");
    CHECK_EQ(mis(r).file.count("composite_sync"), size_t(0));
}

TEST(mister_review_later_does_not_restart) {
    Rig r;
    mis(r).file["video_mode"] = "6";   // the cursor starts on the current screen (CRT 480p); Full HD is one up
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("up,a");
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    r.keys("a,b");
    CHECK_EQ(mis(r).saves, 1);
    CHECK_EQ(mis(r).restarts, 0);
}

TEST(mister_save_failure_keeps_file) {
    Rig r;
    mis(r).file["video_mode"] = "6";   // the cursor starts on the current screen (CRT 480p); Full HD is one up
    r.set("mister.fail", "save");
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("up,a");
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    r.keys("a");
    CHECK_EQ(mis(r).saves, 0);
    CHECK(r.result() != nullptr);
    r.draw();
}

TEST(mister_restart_failure_shows_result) {
    Rig r;
    mis(r).file["video_mode"] = "6";   // the cursor starts on the current screen (CRT 480p); Full HD is one up
    r.set("mister.fail", "restart");
    r.openPage("system/mister.display");
    r.keys("a");                       // the warning first
    r.keys("up,a");
    for (int i = 0; i < 12 && r.active() && r.id() != 100; ++i) r.keys("a");
    r.keys("a,a");
    CHECK_EQ(mis(r).saves, 1);
    CHECK_EQ(mis(r).restarts, 0);
    CHECK(r.result() != nullptr);
}

TEST(mister_all_settings_opens_and_draws) {
    Rig r;
    r.openPage("system/mister.all");
    r.keys("a");                       // the warning first
    CHECK(r.active());
    r.draw();
    r.draw();                          // Global / one core
    r.keys("a");                       // Global MiSTer settings
    r.draw();
    r.keys("a");                       // first group
    r.draw();
    r.keys("a");                       // first option
    r.draw();
    r.keys("b,b,b,b");
    CHECK(!r.active());
}

TEST(mister_all_settings_start_opens_the_review_from_the_lists) {
    Rig r;
    r.openPage("system/mister.all");
    r.keys("a");                       // the warning
    r.keys("start");                   // nothing is waiting: Start does nothing
    CHECK(r.id() != 100);
    r.keys("a,a,a");                   // Global, first group, first option
    r.keys("down,a");                  // another value: staged, the options page is back
    r.keys("start");                   // Start: the review, without leaving All settings first
    CHECK_EQ(r.id(), 100);
}

TEST(mister_all_settings_review_button_is_reached_with_up_and_a_presses_it) {
    Rig r;
    r.openPage("system/mister.all");
    r.keys("a");                       // the warning
    r.keys("a,a,a");                   // Global, first group, first option
    r.keys("down,a");                  // another value: staged, the options page is back
    r.keys("up,up,up,up,up,up,up,up,up,up,up,up");   // to the top row and one more: the button "Review (1)" in the title row
    CHECK(r.id() != 100);
    r.keys("a");                       // A on the button
    CHECK_EQ(r.id(), 100);
}

TEST(mister_all_settings_one_core_writes_into_its_section) {
    Rig r;
    r.openPage("system/mister.all");
    r.keys("a");                       // the warning
    r.draw();
    r.keys("down,a");                  // Settings for one core
    r.draw();
    r.keys("a");                       // Console cores (the other kind is Arcade cores)
    r.draw();
    r.keys("down,down,down,a");        // SNES (Genesis, NES, PSX, SNES)
    r.draw();
    r.keys("a,a");                     // the first group, its first option
    r.draw();
    r.keys("up,a");                    // the cursor starts on "Back to global" (the core sets nothing): one up is a value, staged for SNES only
    r.keys("start");                   // the review
    CHECK_EQ(r.id(), 100);
    r.keys("a");                       // save
    CHECK_EQ(mis(r).saves, 1);
    CHECK(!mis(r).lastSaved.empty());
    CHECK(!mis(r).lastSaved.empty() && mis(r).lastSaved.front().section == "SNES");
    CHECK(mis(r).file.count("vga_mode") == 1 && mis(r).file["vga_mode"] == "rgb");   // [MiSTer] is as it was
}

// Opens the core at the cursor of the list in `keys`, stages one value and saves; returns the section the change went to.
static std::string savedSectionAfter(Rig &r, const char *toTheList, const char *onTheList) {
    r.openPage("system/mister.all");
    r.keys(toTheList);
    r.draw();
    r.keys(onTheList);                 // moves in the list, then A opens the core
    r.draw();
    r.keys("a,a");                     // the first group, its first option
    r.keys("up,a");                    // another value: staged for that core
    r.keys("start,a");                 // review, save
    return mis(r).lastSaved.empty() ? std::string() : mis(r).lastSaved.front().section;
}

TEST(mister_all_settings_arcade_cores_are_their_own_list) {
    Rig r;
    // warning, one core, Arcade cores (the second kind); Arcade-Galaga and Arcade-Pacman
    CHECK_EQ(savedSectionAfter(r, "a,down,a,down,a", "down,a"), std::string("arcade_vertical"));
}

TEST(mister_core_list_jumps_by_letter_and_pages) {
    {
        Rig r;   // Console cores: Genesis, NES, PSX, SNES. The trigger goes G -> N -> P
        CHECK_EQ(savedSectionAfter(r, "a,down,a,a", "lnext,lnext,a"), std::string("PSX"));
    }
    {
        Rig r;   // ... and back from SNES: S -> P
        CHECK_EQ(savedSectionAfter(r, "a,down,a,a", "right,lprev,a"), std::string("PSX"));
    }
    {
        Rig r;   // Right pages: all four fit on one screen, so it lands on the last one
        CHECK_EQ(savedSectionAfter(r, "a,down,a,a", "right,a"), std::string("SNES"));
    }
}

TEST(mister_core_without_a_section_shows_the_global_value) {
    Rig r;
    r.openPage("system/mister.all");
    r.keys("a,down,a,a");              // warning, one core, console cores
    r.keys("a");                       // Genesis: no section of its own
    r.draw();
    r.keys("a,a");                     // Video, first option
    r.draw();
    CHECK(r.active());
}

TEST(mister_keep_flow_keeps) {
    Rig r;
    r.set("mister.check", "confirming");
    r.openPage("system/mister.keep");
    CHECK(r.active());
    r.keys("a");
    CHECK_EQ(mis(r).kept, 1);
    CHECK_EQ(mis(r).undone, 0);
}

TEST(mister_keep_flow_undo_with_b) {
    Rig r;
    r.set("mister.check", "confirming");
    r.openPage("system/mister.keep");
    r.keys("b");
    CHECK_EQ(mis(r).undone, 1);
    CHECK_EQ(mis(r).kept, 0);
}

TEST(mister_keep_flow_undoes_at_zero) {
    Rig r;
    r.set("mister.check", "confirming");
    r.set("mister.seconds", "0");
    r.openPage("system/mister.keep");
    r.wait(1.0f);
    CHECK_EQ(mis(r).undone, 1);
}

TEST(mister_undone_notice_opens) {
    Rig r;
    mis(r).undoneNotice = true;
    r.openPage("system/mister.undone");
    CHECK(r.active());
    r.draw();
}

}  // namespace
}  // namespace tt
