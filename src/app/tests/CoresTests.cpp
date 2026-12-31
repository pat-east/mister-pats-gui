// Settings -> Cores -> System to core association (page id "cores/associations", src/app/settings/cores/SystemCoresPage.cpp).

#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

using K = ui::HintKey;
using patsgui::SystemCore;

// A copy: the rows come from a call and do not outlive it. An unknown id gives an empty row.
SystemCore rowOf(const std::vector<SystemCore> &rows, const std::string &id) {
    for (const SystemCore &row : rows)
        if (row.id == id) return row;
    return SystemCore();
}

TEST(cores_arcade_rows_reach_the_library_service) {
    Rig r;
    CHECK(!r.lib().skipArcade);                                 // off by default
    r.open("cores", "cores.arcade.clearcache");
    CHECK_EQ(r.lib().mraCacheClears, 1);
}

TEST(core_association_lists_the_systems_and_B_leaves) {
    Rig r;
    CHECK(r.openPage("cores/associations"));
    CHECK_EQ(r.stack().size(), r.base() + 1);
    CHECK(r.hasHint(K::A));          // a table with rows: A chooses a core
    r.keys("b");
    CHECK_EQ(r.stack().size(), r.base());
}

TEST(core_association_automatic_takes_the_choice_back) {
    Rig r;
    CHECK(r.openPage("cores/associations"));
    CHECK(rowOf(r.library.systemCores(), "gba").chosen);       // the sample has one chosen core
    r.keys("down,a");                                           // the second system, Game Boy Advance: its cores
    CHECK_EQ(r.stack().size(), r.base() + 2);
    r.keys("up,a");                                             // the cursor starts on the group in use; Automatic is above it
    CHECK_EQ(r.stack().size(), r.base() + 1);                   // chosen: the list is closed
    CHECK(!rowOf(r.library.systemCores(), "gba").chosen);
}

TEST(core_association_a_core_is_chosen_in_two_steps) {
    Rig r;
    CHECK(r.openPage("cores/associations"));
    CHECK(!rowOf(r.library.systemCores(), "amiga").id.empty() && !rowOf(r.library.systemCores(), "amiga").chosen);
    r.keys("a");                                                // Amiga: Automatic is in use, so the cursor starts there
    CHECK_EQ(r.stack().size(), r.base() + 2);
    r.keys("down,a");                                           // the first group, Consoles
    CHECK_EQ(r.stack().size(), r.base() + 3);
    r.keys("a");                                                // its first core
    CHECK_EQ(r.stack().size(), r.base() + 1);                   // both lists are closed
    const SystemCore amiga = rowOf(r.library.systemCores(), "amiga");
    CHECK(amiga.chosen && amiga.core == "GBA");
    r.keys("b");                                                // B leaves the table
    CHECK_EQ(r.stack().size(), r.base());
}

TEST(core_association_B_cancels_without_a_change) {
    Rig r;
    CHECK(r.openPage("cores/associations"));
    r.keys("a,b");
    CHECK_EQ(r.stack().size(), r.base() + 1);
    CHECK(!rowOf(r.library.systemCores(), "amiga").chosen);
}

}  // namespace
}  // namespace tt
