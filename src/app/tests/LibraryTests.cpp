// Build game list, Prepare box art, Core and MRA updates: scripted key sequences against the sample Library service.

#include "app/SampleLibrary.h"
#include "app/SystemsTab.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

// The page ids of the flows (src/app/settings/library/ScanFlow.cpp, ArtworkFlow.cpp, CoreFlow.cpp).
enum { kStart = 0, kDrives = 1, kWork = 2, kOffer = 3, kArtWork = 4, kScanDone = 5, kSystems = 6, kDepth = 7 };            // Build game list
enum { kArtOffer = 0, kArtWorking = 1, kArtDone = 2, kArtExisting = 3 };                                          // Prepare box art on its own
enum { kIntro = 0, kChecking = 1, kList = 2, kReview = 3, kInstalling = 4, kResult = 5, kFailed = 6 };   // Core and MRA updates

using K = ui::HintKey;

void expectResult(Rig &r, ui::Tone tone, const char *what) {
    ui::WizardResult *res = r.result();
    CHECK_MSG(res != nullptr, std::string(what) + ": not on a Result page, page id " + std::to_string(r.id()));
    if (res) CHECK_MSG(res->tone == tone, std::string(what) + ": the Result has the wrong tone");
}

// ================================================================================================ Build game list

TEST(scan_happy_path) {
    Rig r;
    r.open("library", "library.build");
    CHECK_EQ(r.id(), int(kStart));
    CHECK_EQ(r.hintLine(), std::string("A Start | B Close"));
    CHECK_EQ(r.lib().scanStarts, 0);
    r.keys("a");
    CHECK_EQ(r.id(), int(kDrives));
    CHECK(r.hasHint(K::Start));                     // two drives, both checked: Start is offered
    r.keys("start");
    CHECK_EQ(r.id(), int(kSystems));                // with a saved game list: which systems? (All systems by default)
    CHECK_EQ(r.lib().scanStarts, 0);
    r.keys("start");
    CHECK_EQ(r.id(), int(kDepth));                  // how deep: 1, 2, 3, 5, 8, 13, the cursor on 3
    CHECK_EQ(r.lib().scanStarts, 0);
    r.keys("a");
    CHECK_EQ(r.id(), int(kWork));
    CHECK_EQ(r.lib().scanStarts, 1);
    CHECK_EQ(r.lib().scanDepthSet, 3);
    CHECK_EQ(r.lib().lastScanRoots.size(), size_t(2));
    CHECK(r.lib().lastScanSystems.empty());         // everything
    CHECK(r.cancellableBusy());
    CHECK_EQ(r.hintWord(K::B), std::string("Cancel"));
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kOffer));                  // the scan finished: the box-art offer
    CHECK_EQ(r.lib().tasksClosed, 0);               // the visit is not over yet
    r.keys("b");                                    // Skip
    CHECK_EQ(r.id(), int(kScanDone));
    expectResult(r, ui::Tone::Done, "scan done");
    CHECK_EQ(r.hintWord(K::AB), std::string("Done"));
    r.keys("a");
    CHECK(!r.active());
    CHECK_EQ(r.lib().tasksClosed, 1);
    CHECK_EQ(r.lib().artworkStarts, 0);
}

TEST(scan_depth_page_offers_the_levels_and_starts_with_the_chosen_one) {
    {   // down twice from 3: 8 levels; the systems chosen before are kept
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,down,down,a,start");        // SNES only
        CHECK_EQ(r.id(), int(kDepth));
        r.keys("down,down,a");                      // 3 -> 5 -> 8
        CHECK_EQ(r.id(), int(kWork));
        CHECK_EQ(r.lib().scanDepthSet, 8);
        CHECK_EQ(r.lib().lastScanSystems.size(), size_t(1));
    }
    {   // the first row is 1, the last 13
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,start,up,up,a");
        CHECK_EQ(r.lib().scanDepthSet, 1);
        Rig q;
        q.open("library", "library.build");
        q.keys("a,start,start,down,down,down,down,a");
        CHECK_EQ(q.lib().scanDepthSet, 13);
    }
    {   // B goes back to the systems; nothing was started
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,start,b");
        CHECK_EQ(r.id(), int(kSystems));
        CHECK_EQ(r.lib().scanStarts, 0);
    }
    {   // without a saved game list B goes back to the drives
        Rig r;
        r.set("library.systems", "none");
        r.open("library", "library.build");
        r.keys("a,start,b");
        CHECK_EQ(r.id(), int(kDrives));
    }
}

TEST(scan_with_box_art_to_the_end) {
    Rig r;
    r.open("library", "library.build");
    r.keys("a,start,start,a");
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kOffer));
    r.keys("start");                                // all systems
    CHECK_EQ(r.id(), int(kArtWork));
    CHECK_EQ(r.lib().artworkStarts, 1);
    CHECK_EQ(r.lib().lastArtworkKey, std::string(""));
    r.wait(3.0f);
    CHECK_EQ(r.id(), int(kScanDone));
    expectResult(r, ui::Tone::Done, "scan + art done");
    r.keys("b");                                    // B closes a Result as well
    CHECK(!r.active());
    CHECK_EQ(r.lib().tasksClosed, 1);
}

TEST(missing_box_art_refetch_all_by_start_and_by_the_button) {
    {
        Rig r;
        r.openPage("library/missing");
        CHECK(r.flow() == nullptr);
        r.keys("start");                                // the quick key: all of them
        CHECK(r.flow() != nullptr);                     // the box art run's progress page
    }
    {
        Rig r;
        r.openPage("library/missing");
        r.keys("up,up");                                // from the first row to "Re-fetch all" in the title row
        CHECK(r.flow() == nullptr);
        r.keys("a");                                    // A on the button
        CHECK(r.flow() != nullptr);
    }
}

TEST(scan_done_shows_rows_and_offers_the_missing_box_art_list) {
    Rig r;
    r.open("library", "library.build");
    r.keys("a,start,start,a,wait4,start,wait3");      // the scan, then the box art run of all systems
    CHECK_EQ(r.id(), int(kScanDone));
    ui::WizardResult *res = r.result();
    CHECK(res != nullptr);
    if (res) {
        CHECK(res->rows.size() >= 5);               // systems, games, covers, backgrounds, (already there,) not found: rows, not a sentence of numbers
        CHECK(res->changed.empty());
    }
    CHECK(r.hasHint(K::Y));                         // some games had no cover: the way to the list is right here
    CHECK_EQ(r.hintWord(K::Y), std::string("Show missing box art"));
    r.keys("y");
    CHECK(r.flow() == nullptr);                     // the flow handed over to the Missing box art page
    CHECK(!r.stack().empty());
    CHECK_EQ(r.lib().tasksClosed, 1);               // and the visit counts as ended once
}

TEST(scan_drives_toggling) {
    Rig r;
    r.open("library", "library.build");
    r.keys("a");
    // uncheck the first drive: only /media/usb0 is searched
    r.keys("a,start,start,a");
    CHECK_EQ(r.id(), int(kWork));
    CHECK_EQ(r.lib().lastScanRoots.size(), size_t(1));
    CHECK_EQ(r.lib().lastScanRoots[0], std::string("/media/usb0"));
}

TEST(scan_all_drives_unchecked_blocks_start) {
    Rig r;
    r.open("library", "library.build");
    r.keys("a");
    r.keys("a,down,a");                             // both unchecked
    CHECK(!r.hasHint(K::Start));                    // the way on is not offered
    r.keys("start");
    CHECK_EQ(r.id(), int(kDrives));                 // and Start does nothing
    CHECK_EQ(r.lib().scanStarts, 0);
    r.keys("a");                                    // check the second again
    CHECK(r.hasHint(K::Start));
    r.keys("start,start,a");
    CHECK_EQ(r.id(), int(kWork));
    CHECK_EQ(r.lib().scanStarts, 1);
    CHECK_EQ(r.lib().lastScanRoots.size(), size_t(1));
    CHECK_EQ(r.lib().lastScanRoots[0], std::string("/media/usb0"));
}

TEST(scan_no_drives) {
    Rig r;
    r.set("library.roots", "none");
    r.open("library", "library.build");
    r.keys("a");
    CHECK_EQ(r.id(), int(kDrives));
    CHECK(!r.hasHint(K::Start));
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.keys("start");
    CHECK_EQ(r.id(), int(kDrives));
    CHECK_EQ(r.lib().scanStarts, 0);
    r.set("library.roots", "two");
    r.keys("a");                                    // Try again: the drives are read anew
    CHECK(r.hasHint(K::Start));
    r.keys("start,start,a");
    CHECK_EQ(r.id(), int(kWork));
    CHECK_EQ(r.lib().scanStarts, 1);
}

TEST(scan_systems_page_chooses_what_to_read_again) {
    {   // only SNES: the scan is limited to it (the rest of the saved game list stays)
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start");
        CHECK_EQ(r.id(), int(kSystems));
        CHECK(r.hasHint(K::Start));
        r.keys("down,down,a");                      // All systems, NES, SNES: choosing SNES clears All systems
        r.keys("start,a");                          // then the depth page
        CHECK_EQ(r.id(), int(kWork));
        CHECK_EQ(r.lib().scanStarts, 1);
        CHECK_EQ(r.lib().lastScanSystems.size(), size_t(1));
        CHECK(!r.lib().lastScanSystems.empty() && r.lib().lastScanSystems[0] == "SNES");
        CHECK_EQ(r.lib().lastScanRoots.size(), size_t(2));   // the drives of the page before
    }
    {   // two systems, then All systems again: a full scan
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,down,a,down,a");
        r.keys("up,up,a");                          // All systems clears the others
        r.keys("start,a");
        CHECK_EQ(r.id(), int(kWork));
        CHECK(r.lib().lastScanSystems.empty());
    }
    {   // B goes back to the drives; nothing was started
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,b");
        CHECK_EQ(r.id(), int(kDrives));
        CHECK_EQ(r.lib().scanStarts, 0);
    }
    {   // no saved game list yet: nothing to choose between, the drives page starts the scan
        Rig r;
        r.set("library.systems", "none");
        r.open("library", "library.build");
        r.keys("a,start,a");
        CHECK_EQ(r.id(), int(kWork));
        CHECK_EQ(r.lib().scanStarts, 1);
    }
}

TEST(scan_back_at_every_step) {
    {   // Start: B closes the visit (Classic: "Do this later")
        Rig r;
        r.open("library", "library.build");
        r.keys("b");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
        CHECK_EQ(r.lib().scanStarts, 0);
    }
    {   // Drives: B back to Start, then B closes; nothing was started
        Rig r;
        r.open("library", "library.build");
        r.keys("a,b");
        CHECK_EQ(r.id(), int(kStart));
        CHECK_EQ(r.lib().tasksClosed, 0);
        r.keys("b");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
        CHECK_EQ(r.lib().scanStarts, 0);
    }
    {   // Working: B stops the scan; the result says Stopped (a Warning, not a failure) and A ends the visit
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,start,a,wait0.5,b");
        CHECK_EQ(r.id(), int(kScanDone));
        expectResult(r, ui::Tone::Warning, "stopped scan");
        CHECK(r.result() && !r.result()->status.empty());   // its own status word ("Stopped")
        CHECK_EQ(r.hintWord(K::AB), std::string("Done"));
        CHECK_EQ(r.lib().scan().state, ScanProgress::State::Failed);   // the service stopped it
        r.keys("a");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
    }
    {   // Offer: B is Skip and shows what the scan did
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,start,a,wait4");
        CHECK_EQ(r.id(), int(kOffer));
        CHECK_EQ(r.hintWord(K::B), std::string("Skip"));
        r.keys("b");
        CHECK_EQ(r.id(), int(kScanDone));
        expectResult(r, ui::Tone::Done, "skip");
    }
    {   // Box-art working: B stops it; the finished scan stays a success
        Rig r;
        r.open("library", "library.build");
        r.keys("a,start,start,a,wait4,start,wait0.5,b");
        CHECK_EQ(r.id(), int(kScanDone));
        expectResult(r, ui::Tone::Done, "scan ok, art stopped");
        r.keys("a");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
    }
}

TEST(scan_failed_and_try_again) {
    Rig r;
    r.set("library.scan.ends", "failed");
    r.open("library", "library.build");
    r.keys("a,start,start,a");
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kScanDone));
    expectResult(r, ui::Tone::Error, "scan failed");
    CHECK(r.result() && !r.result()->details.empty());     // the service text only as Details
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    CHECK_EQ(r.lib().tasksClosed, 0);
    r.set("library.scan.ends", "done");
    r.keys("a");                                           // Try again goes back to the drives
    CHECK_EQ(r.id(), int(kDrives));
    CHECK_EQ(r.lib().tasksClosed, 0);                      // the visit goes on
    r.keys("start,start,a");
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kOffer));
    CHECK_EQ(r.lib().scanStarts, 2);
    r.keys("b,a");
    CHECK(!r.active());
    CHECK_EQ(r.lib().tasksClosed, 1);
}

TEST(scan_no_drives_found_by_the_scan) {
    Rig r;
    r.set("library.scan.ends", "nodrives");
    r.open("library", "library.build");
    r.keys("a,start,start,a,wait1.5");
    CHECK_EQ(r.id(), int(kScanDone));
    expectResult(r, ui::Tone::Error, "nodrives");
    r.keys("b");
    CHECK(!r.active());
    CHECK_EQ(r.lib().tasksClosed, 1);
}

TEST(scan_gui_closes_while_working) {
    Rig r;
    r.open("library", "library.build");
    r.keys("a,start,start,a,wait0.5");
    r.guiCloses();
    CHECK(r.stack().empty());
    CHECK_MSG(r.lib().scan().state != ScanProgress::State::Discovering && r.lib().scan().state != ScanProgress::State::Scanning,
              "the scan still runs after the GUI closed");
    CHECK(r.lib().tasksClosed <= 1);
}

TEST(scan_task_closed_once_on_every_end) {
    // every way the visit can end: libraryTaskClosed() exactly once
    const char *paths[] = {"b", "a,b,b,b", "a,start,start,a,wait0.5,b,a", "a,start,start,a,wait4,b,a", "a,start,start,a,wait4,b,b", "a,start,start,a,wait4,start,wait3,a",
                           "a,start,start,a,wait4,start,wait0.5,b,b"};
    for (const char *p : paths) {
        Rig r;
        r.open("library", "library.build");
        r.keys(p);
        CHECK_MSG(!r.active(), std::string("the visit did not end: ") + p);
        CHECK_MSG(r.lib().tasksClosed == 1, std::string("libraryTaskClosed called ") + std::to_string(r.lib().tasksClosed) + " times for " + p);
    }
}

// ================================================================================================ Prepare box art

TEST(artwork_all_systems_by_default) {
    Rig r;
    r.open("library", "library.boxart");
    CHECK_EQ(r.id(), int(kArtOffer));
    CHECK(r.hasHint(K::Start));
    CHECK_EQ(r.hintWord(K::B), std::string("Skip"));
    r.keys("start,a");
    CHECK_EQ(r.id(), int(kArtWorking));
    CHECK_EQ(r.lib().artworkStarts, 1);
    CHECK_EQ(r.lib().lastArtworkKey, std::string(""));       // empty = all systems
    CHECK(!r.lib().lastArtworkReload);                        // keeping what is there is the default
}

TEST(artwork_reload_for_the_region) {
    Rig r;
    r.open("library", "library.boxart");
    r.keys("down,a,start");
    CHECK_EQ(r.id(), int(kArtExisting));
    CHECK_EQ(r.lib().artworkStarts, 0);
    r.keys("b");
    CHECK_EQ(r.id(), int(kArtOffer));
    r.keys("start,down,a");
    CHECK_EQ(r.id(), int(kArtWorking));
    CHECK(r.lib().lastArtworkReload);
}

TEST(artwork_selection_rules) {
    struct Case { const char *keys; const char *expect; const char *why; };
    const Case cases[] = {
        {"down,a", "NES", "choosing a system clears All systems"},
        {"down,a,down,a", "NES,SNES", "two systems"},
        {"down,a,down,a,down,a", "NES,SNES,MegaDrive", "three systems"},
        {"down,a,a", "", "clearing the last system chooses All systems again"},
        {"down,a,down,a,a", "NES", "clearing one of two keeps the other"},
        {"down,a,down,a,up,up,a", "", "choosing All systems clears the systems"},
        {"down,a,down,a,up,up,a,down,a", "NES", "a system after All systems again: only that one"},
        {"a", "", "A on All systems when it is checked: it stays checked (nothing else is)"},
    };
    for (const Case &c : cases) {
        Rig r;
        r.open("library", "library.boxart");
        r.note(c.why);
        r.keys(c.keys);
        r.keys("start,a");
        CHECK_EQ(r.id(), int(kArtWorking));
        CHECK_MSG(r.lib().lastArtworkKey == c.expect, std::string(c.why) + ": started with \"" + r.lib().lastArtworkKey + "\", want \"" + c.expect + "\"");
    }
}

TEST(artwork_no_systems_means_one_question) {
    Rig r;
    r.set("library.systems", "none");
    r.open("library", "library.boxart");
    CHECK(!r.hasHint(K::A) || r.hintWord(K::A) != "Select");   // nothing to choose
    r.keys("start,a");
    CHECK_EQ(r.id(), int(kArtWorking));
    CHECK_EQ(r.lib().lastArtworkKey, std::string(""));
}

TEST(artwork_skip_closes_the_visit) {
    Rig r;
    r.open("library", "library.boxart");
    r.keys("b");
    CHECK(!r.active());
    CHECK_EQ(r.lib().artworkStarts, 0);
    CHECK_EQ(r.lib().tasksClosed, 1);
}

TEST(artwork_done_outcomes) {
    {   // finished
        Rig r;
        r.open("library", "library.boxart");
        r.keys("start,a,wait3");
        CHECK_EQ(r.id(), int(kArtDone));
        expectResult(r, ui::Tone::Done, "art done");
        CHECK(r.result() && (!r.result()->changed.empty() || !r.result()->rows.empty()));
        r.keys("a");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
    }
    {   // stopped by B: a Warning with its own word, nothing failed
        Rig r;
        r.open("library", "library.boxart");
        r.keys("start,a,wait1.2,b");
        CHECK_EQ(r.id(), int(kArtDone));
        expectResult(r, ui::Tone::Warning, "art stopped");
        CHECK(r.result() && !r.result()->status.empty());
        r.keys("b");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
    }
    {   // no cover matched: an Error with Try again, which goes back to the offer
        Rig r;
        r.set("library.art.ends", "nomatch");
        r.open("library", "library.boxart");
        r.keys("start,a,wait0.3");
        CHECK_EQ(r.id(), int(kArtDone));
        expectResult(r, ui::Tone::Error, "art nomatch");
        CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
        CHECK_EQ(r.lib().tasksClosed, 0);
        r.keys("a");
        CHECK_EQ(r.id(), int(kArtOffer));
        r.set("library.art.ends", "done");
        r.keys("start,a,wait3");
        CHECK_EQ(r.id(), int(kArtDone));
        expectResult(r, ui::Tone::Done, "art retried");
        r.keys("a");
        CHECK(!r.active());
        CHECK_EQ(r.lib().tasksClosed, 1);
        CHECK_EQ(r.lib().artworkStarts, 2);
    }
}

TEST(artwork_gui_closes_while_working) {
    Rig r;
    r.open("library", "library.boxart");
    r.keys("start,a,wait0.5");
    r.guiCloses();
    CHECK(r.stack().empty());
    CHECK_MSG(r.lib().artwork().state != ArtworkProgress::State::Working && r.lib().artwork().state != ArtworkProgress::State::Preparing,
              "the box-art job still runs after the GUI closed");
    CHECK_MSG(r.lib().tasksClosed == 1, "the GUI closed during the box-art job: libraryTaskClosed() was not called, so covers fetched in this visit reach the image cache only at the next reload");
}

// ================================================================================================ Core and MRA updates

TEST(cores_offline) {
    Rig r;
    r.set("library.online", "0");
    r.open("cores", "library.coreupdates");
    CHECK_EQ(r.id(), int(kIntro));
    CHECK(!r.hasHint(K::A));                        // greyed out while offline: no A, the reason line says why
    r.keys("a,start,start");
    CHECK_EQ(r.id(), int(kIntro));
    CHECK_EQ(r.lib().coreChecks, 0);
    r.set("library.online", "1");
    r.wait(2.5f);                                   // the page looks again every 2 s
    CHECK(r.hasHint(K::A));
    r.keys("a");
    CHECK_EQ(r.id(), int(kChecking));
    CHECK_EQ(r.lib().coreChecks, 1);
}

TEST(cores_check_list_review_install) {
    Rig r;
    r.open("cores", "library.coreupdates");
    CHECK_EQ(r.id(), int(kIntro));
    r.keys("a");
    CHECK_EQ(r.id(), int(kChecking));
    CHECK_EQ(r.hintWord(K::B), std::string("Cancel"));
    r.wait(3.5f);
    CHECK_EQ(r.id(), int(kList));
    CHECK(r.hasHint(K::Start));                     // some files are preselected (missing or changed)
    r.keys("start");
    CHECK_EQ(r.id(), int(kReview));
    r.keys("b");
    CHECK_EQ(r.id(), int(kList));                   // Review: B goes back to the list
    r.keys("start,a");
    CHECK_EQ(r.id(), int(kInstalling));
    CHECK_EQ(r.lib().coreInstalls, 1);
    CHECK(!r.hasHint(K::B));                        // no cancel, no hint
    r.keys("b");                                    // swallowed
    CHECK_EQ(r.id(), int(kInstalling));
    r.wait(30.0f);
    CHECK_EQ(r.id(), int(kResult));
    expectResult(r, ui::Tone::Done, "install ok");
    r.keys("a");
    CHECK(!r.active());
}

TEST(cores_filters_and_selection_survive_review) {
    Rig r;
    r.open("cores", "library.coreupdates");
    r.keys("a,wait3.5");
    CHECK_EQ(r.id(), int(kList));
    const auto selected = [&r]() {
        int n = 0;
        for (const CoreMraFile &f : r.lib().cores().entries) n += f.selected ? 1 : 0;
        return n;
    };
    const int before = selected();
    CHECK(before > 0);
    r.keys("left,right,right,left");                // the filter wraps around (needs update / all / up to date / changed)
    CHECK_EQ(r.id(), int(kList));
    r.keys("a");                                    // toggles the file under the cursor (a file that needs an update)
    const int after = selected();
    CHECK(after != before);
    r.keys("start,b");                              // Review and back
    CHECK_EQ(r.id(), int(kList));
    CHECK_EQ(selected(), after);                    // Review back keeps the selection
    r.keys("x");                                    // X selects every missing or outdated file again
    CHECK_EQ(selected(), before);
    CHECK_EQ(r.lib().coreInstalls, 0);
}

TEST(cores_nothing_selected_blocks_review) {
    Rig r;
    r.set("library.cores.count", "6");
    r.open("cores", "library.coreupdates");
    r.keys("a,wait3.5");
    CHECK_EQ(r.id(), int(kList));
    // deselect everything that is selected: with the filter on "needs update" the rows are exactly those
    for (int i = 0; i < 8; ++i) r.keys("a,down");
    int n = 0;
    for (const CoreMraFile &f : r.lib().cores().entries) n += f.selected ? 1 : 0;
    if (n == 0) {
        CHECK(!r.hasHint(K::Start));
        r.keys("start");
        CHECK_EQ(r.id(), int(kList));
    }
}

TEST(cores_check_again_with_y) {
    Rig r;
    r.open("cores", "library.coreupdates");
    r.keys("a,wait3.5");
    CHECK_EQ(r.id(), int(kList));
    CHECK_EQ(r.lib().coreFreshChecks, 0);
    r.keys("y");
    CHECK_EQ(r.id(), int(kChecking));
    CHECK_EQ(r.lib().coreFreshChecks, 1);
    r.wait(3.5f);
    CHECK_EQ(r.id(), int(kList));
}

TEST(cores_check_fails) {
    Rig r;
    r.set("library.cores.ends", "failed");
    r.open("cores", "library.coreupdates");
    r.keys("a,wait3");
    CHECK_EQ(r.id(), int(kFailed));
    expectResult(r, ui::Tone::Error, "check failed");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.keys("a");                                    // back to the intro (Classic)
    CHECK_EQ(r.id(), int(kIntro));
    r.set("library.cores.ends", "ready");
    r.keys("a,wait3.5");
    CHECK_EQ(r.id(), int(kList));
}

TEST(cores_install_fails) {
    {   // one file of many fails: a Warning that lists what was installed and what was not; Try again checks anew
        Rig r;
        r.set("library.install.ends", "failed");
        r.open("cores", "library.coreupdates");
        r.keys("a,wait3.5,start,a,wait30");
        CHECK_EQ(r.id(), int(kResult));
        expectResult(r, ui::Tone::Warning, "install partly failed");
        CHECK(r.result() && r.result()->items.size() == 2);
        CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
        r.keys("a");
        CHECK_EQ(r.id(), int(kIntro));
    }
    {   // the only file fails: an Error
        Rig r;
        r.set("library.cores.count", "2");
        r.set("library.install.ends", "failed");
        r.open("cores", "library.coreupdates");
        r.keys("a,wait3.5,start,a,wait10");
        CHECK_EQ(r.id(), int(kResult));
        expectResult(r, ui::Tone::Error, "install failed");
        r.keys("b");
        CHECK(!r.active());
    }
}

TEST(cores_back_at_every_step) {
    {   // intro: B closes
        Rig r;
        r.open("cores", "library.coreupdates");
        r.keys("b");
        CHECK(!r.active());
    }
    {   // checking: B stops the check and closes the flow
        Rig r;
        r.open("cores", "library.coreupdates");
        r.keys("a,wait0.5,b");
        CHECK(!r.active());
        CHECK(r.lib().cores().phase != CoreMraProgress::Phase::Checking);
    }
    {   // list: B closes the whole flow
        Rig r;
        r.open("cores", "library.coreupdates");
        r.keys("a,wait3.5,b");
        CHECK(!r.active());
    }
    {   // review: B back to the list, B again closes
        Rig r;
        r.open("cores", "library.coreupdates");
        r.keys("a,wait3.5,start,b");
        CHECK_EQ(r.id(), int(kList));
        r.keys("b");
        CHECK(!r.active());
    }
    {   // result: A and B both end it
        Rig r;
        r.open("cores", "library.coreupdates");
        r.keys("a,wait3.5,start,a,wait30,b");
        CHECK(!r.active());
    }
}

TEST(covers_on_the_sd_card_is_off_by_default_and_switches_with_a) {
    Rig r;
    r.tab.focusCategoryForTest("library");
    r.keys("down,down,down");                       // Build game list, Game folders, Prepare box art, then the switch
    CHECK(!r.lib().cardCovers);
    r.keys("a");
    CHECK(r.lib().cardCovers);
    r.keys("a");
    CHECK(!r.lib().cardCovers);
}

// ================================================================================================ TheGamesDB API key

void typeText(Rig &r, const std::string &text) { for (char c : text) r.press(textEvent(c)); }

TEST(tgdb_boxart_source_is_off_by_default_and_switches_with_a) {
    Rig r;
    r.tab.focusCategoryForTest("gamedata");         // the cursor is on the first row; the switch is the ninth
    r.keys("down,down,down,down,down,down,down,down");
    CHECK(!r.lib().tgdbBoxart);                     // off by default: the box art run does not spend the allowance
    r.keys("a");
    CHECK(r.lib().tgdbBoxart);
    r.keys("a");
    CHECK(!r.lib().tgdbBoxart);
}

TEST(region_order_and_what_goes_with_it_are_chosen_under_game_data) {
    Rig r;
    r.tab.focusCategoryForTest("gamedata");   // Region order is the third row, then Pictures follow and Description language
    CHECK_EQ(r.lib().regionOrder(), std::string("us,eu,jp"));
    r.keys("down,down,a");                    // the list of orders opens, nothing changes yet
    CHECK_EQ(r.stack().size(), size_t(1));
    CHECK_EQ(r.lib().regionOrder(), std::string("us,eu,jp"));
    r.keys("down,a");
    CHECK_EQ(r.lib().regionOrder(), std::string("us,jp,eu"));
    CHECK_EQ(r.stack().size(), size_t(0));
    r.keys("down,a");                         // Pictures follow: a dialog with both choices
    CHECK_EQ(r.stack().size(), size_t(1));
    CHECK(!r.lib().artRegionFromFile());
    r.keys("down,a");
    CHECK(r.lib().artRegionFromFile());
    CHECK_EQ(r.stack().size(), size_t(0));
    r.keys("down,a");
    CHECK_EQ(r.lib().language(), std::string("de"));
}

TEST(tgdb_key_is_entered_saved_and_tested_at_once) {
    Rig r;
    r.open("gamedata", "library.tgdb.key");
    CHECK(r.tab.wantsText());                       // a keyboard is open: a physical keyboard types into it
    CHECK_EQ(r.lib().tgdbKeySaves, 0);
    typeText(r, "0123abcdEF-key_9");
    r.keys("start");                                // Enter: Done
    CHECK_EQ(r.lib().tgdbKeySaves, 1);
    CHECK_EQ(r.lib().tgdbKey, std::string("0123abcdEF-key_9"));
    CHECK(r.lib().tgdb.configured);
    CHECK_EQ(r.lib().tgdbChecks, 1);                // a new key is tested at once
    CHECK(!r.tab.wantsText());
    CHECK_EQ(r.stack().size(), size_t(0));          // the entry is closed
}

TEST(tgdb_key_empty_removes_it_and_tests_nothing) {
    Rig r;
    r.lib().tgdbKey = "oldkey";
    r.lib().tgdb.configured = true;
    r.open("gamedata", "library.tgdb.key");
    r.keys("start");                                // nothing typed, Done
    CHECK_EQ(r.lib().tgdbKeySaves, 1);
    CHECK_EQ(r.lib().tgdbKey, std::string());
    CHECK(!r.lib().tgdb.configured);
    CHECK_EQ(r.lib().tgdbChecks, 0);
}

TEST(tgdb_key_with_a_space_or_a_quote_is_not_taken) {
    Rig r;
    r.open("gamedata", "library.tgdb.key");
    typeText(r, "ab\"cd");
    r.keys("start");
    CHECK_EQ(r.lib().tgdbKeySaves, 0);              // a check message, nothing was saved
    CHECK_EQ(r.stack().size(), size_t(1));          // the keyboard is still there
}

TEST(tgdb_key_that_cannot_be_saved_says_so) {
    Rig r;
    r.lib().saveFails = true;
    r.open("gamedata", "library.tgdb.key");
    typeText(r, "abc");
    r.keys("start");
    CHECK_EQ(r.lib().tgdbKeySaves, 1);
    CHECK(!r.lib().tgdb.configured);                // nothing changed
    CHECK(r.stack().size() >= size_t(1));           // an error page, not a silent close
}

TEST(tgdb_row_without_a_key_opens_the_entry_and_with_a_key_tests_it) {
    {
        Rig r;                                      // no key: the row leads to where it is entered
        r.open("gamedata", "library.tgdb");
        CHECK(r.tab.wantsText());
        CHECK_EQ(r.lib().tgdbChecks, 0);
    }
    {
        Rig r;
        r.lib().tgdb.configured = true;
        r.open("gamedata", "library.tgdb");
        CHECK(!r.tab.wantsText());
        CHECK_EQ(r.lib().tgdbChecks, 1);            // with a key the row tests it, as before
    }
}

// Systems tab: a system whose BIOS check found a gap gets the "BIOS missing" second line when the check's answer arrives (it comes in the background).
struct BiosGapLibrary : patsgui::SampleLibrary {
    std::vector<patsgui::SystemId> gaps;
    std::vector<patsgui::SystemId> systemsMissingBios() override { return gaps; }
};

TEST(systems_tab_redraws_when_the_bios_answer_changes) {
    BiosGapLibrary lib;
    patsgui::Services services{lib};
    patsgui::SystemsTab tab(services);
    CHECK(!tab.update(0.1f));            // no answer yet: nothing to show
    lib.gaps = {lib.systems().front().id};
    CHECK(tab.update(0.1f));             // the check finished: one redraw
    CHECK(!tab.update(0.1f));            // the same answer again: none
    lib.gaps.clear();
    CHECK(tab.update(0.1f));             // the gap was closed: the line goes away
}

}  // namespace
}  // namespace tt

using tt::Rig;

TEST(game_folders_save_switches_and_offers_the_build) {
    Rig r;
    r.open("library", "library.folders");
    r.keys("start");
    CHECK_EQ(r.lib().folderSaves, 0);   // nothing changed: nothing to save
    r.keys("right,down,a");             // merge, and the SD card off
    r.keys("start");
    CHECK_EQ(r.lib().folderSaves, 1);
    CHECK(r.lib().folders.merge);
    CHECK(!r.lib().folders.entries[0].on);
}

TEST(game_folders_leaving_asks_and_discards) {
    Rig r;
    r.open("library", "library.folders");
    r.keys("down,down,down,x,b");   // remove the added folder, then leave
    r.keys("a");                    // discard
    CHECK_EQ(r.lib().folderSaves, 0);
    CHECK_EQ(r.lib().folders.entries.size(), size_t(3));
    r.wait(0.3f);
    CHECK(!r.active());
}


TEST(data_sources_are_ordered_by_grabbing_and_general_sets_every_kind) {
    Rig r;
    const auto ids = [&](const char *kind) {
        std::string out;
        for (const auto &c : r.lib().sourceOrder(kind)) out += (out.empty() ? "" : ",") + c.id + (c.on ? "" : "-off");
        return out;
    };
    r.open("gamedata", "library.sources");
    CHECK_EQ(r.stack().size(), size_t(1));
    r.keys("down,down,a");                    // General, Title, Box art
    CHECK_EQ(r.stack().size(), size_t(2));
    r.keys("a,down");                         // grab libretro and move it: nothing is stored before the drop
    CHECK_EQ(ids("boxart"), std::string("libretro,screenscraper,thegamesdb"));
    r.keys("a");
    CHECK_EQ(ids("boxart"), std::string("screenscraper,libretro,thegamesdb"));
    r.keys("a,down,b");                       // B puts a grabbed source back
    CHECK_EQ(ids("boxart"), std::string("screenscraper,libretro,thegamesdb"));
    r.keys("x");
    CHECK_EQ(ids("boxart"), std::string("screenscraper,libretro-off,thegamesdb"));
    r.keys("y");
    CHECK_EQ(ids("boxart"), std::string("libretro,screenscraper,thegamesdb"));
    r.keys("b,up,up,a");                      // General: the title list keeps the file name first
    r.keys("down,down,down,a,up,up,up,a");
    CHECK_EQ(ids("facts"), std::string("thegamesdb,libretro,launchbox,screenscraper"));
    CHECK_EQ(ids("title"), std::string("file,thegamesdb,launchbox,screenscraper"));
    CHECK_EQ(ids("description"), std::string("thegamesdb,screenscraper"));
    r.keys("b,b");
    CHECK_EQ(r.stack().size(), size_t(0));
}

TEST(a_source_that_is_not_set_up_is_not_listed_and_keeps_its_place) {
    Rig r;
    r.lib().offline = {"screenscraper", "thegamesdb"};   // switched off, no key: also while the order is changed
    r.open("gamedata", "library.sources");
    r.keys("down,a");                          // Title: file name and LaunchBox
    r.keys("down,a,up,a");
    r.lib().offline.clear();
    const auto title = r.lib().sourceOrder("title");
    CHECK_EQ(title.size(), size_t(4));
    CHECK_EQ(title[0].id, std::string("launchbox"));
    CHECK_EQ(title[1].id, std::string("file"));
    CHECK_EQ(title[2].id, std::string("screenscraper"));
    r.lib().offline = {"screenscraper", "thegamesdb", "libretro", "launchbox"};   // nothing left, also under an open list
    r.keys("down,a,x,y,b,b,b");
    CHECK_EQ(r.stack().size(), size_t(0));
}
