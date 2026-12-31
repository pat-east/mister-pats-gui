// The short system names of the CRT displays (src/app/SystemNames.h).

#include "app/Library.h"
#include "app/SystemNames.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

using namespace patsgui;

// The CRT displays are on for the length of one test.
struct Crt {
    bool before;
    Crt() : before(compactDisplay()) { compactDisplay() = true; }
    ~Crt() { compactDisplay() = before; }
};

struct Region {
    std::string before;
    explicit Region(const char *region) : before(systemRegion()) { systemRegion() = region; }
    ~Region() { systemRegion() = before; }
};

TEST(a_system_is_called_as_in_the_first_region) {
    {
        Region pal("eu");
        CHECK_EQ(getSystemName("TurboGrafx-16"), std::string("PC Engine"));
        CHECK_EQ(getSystemName("Genesis 32X"), std::string("Mega Drive 32X"));
        CHECK_EQ(getSystemName("Mega Drive"), std::string("Mega Drive"));
    }
    {
        Region usa("us");
        CHECK_EQ(getSystemName("Mega Drive"), std::string("Genesis"));
        CHECK_EQ(getSystemName("Mega CD"), std::string("Sega CD"));
    }
    Region japan("jp");
    CHECK_EQ(getSystemName("SNES"), std::string("Super Famicom"));
    CHECK_EQ(getSystemName("PlayStation"), std::string("PlayStation"));
    Crt crt;
    CHECK_EQ(getSystemName("SNES", true), std::string("SFC"));
}

TEST(the_four_names_of_the_owner_are_short_on_the_crt) {
    Crt crt;
    Region usa("us");
    CHECK_EQ(getSystemName("Commodore 64", true), std::string("C64"));
    CHECK_EQ(getSystemName("Game Boy Advance", true), std::string("GBA"));
    CHECK_EQ(getSystemName("TurboGrafx-16", true), std::string("TGFX-16"));
    CHECK_EQ(getSystemName("Master System", true), std::string("SMS"));
}

TEST(the_full_name_is_kept_unless_the_short_one_is_asked_for_on_the_crt) {
    {
        Crt crt;
        CHECK_EQ(getSystemName("Commodore 64", false), std::string("Commodore 64"));   // Settings pass nothing
        CHECK_EQ(getSystemName("Master System"), std::string("Master System"));
    }
    CHECK_EQ(getSystemName("Commodore 64", true), std::string("Commodore 64"));   // Full HD: the full name even when asked
}

TEST(a_name_without_an_entry_stays_whole_in_both_forms) {
    Crt crt;
    CHECK_EQ(getSystemName("SNES", true), std::string("SNES"));
    CHECK_EQ(getSystemName("Some new system", true), std::string("Some new system"));
    CHECK(shortSystemName("SNES").empty());
}

TEST(short_names_are_found_without_regard_to_case_and_by_database_key) {
    Crt crt;
    CHECK_EQ(getSystemName("game boy advance", true), std::string("GBA"));
    CHECK_EQ(getSystemName("TGFX16", true), std::string("TGFX-16"));
}

}  // namespace
}  // namespace tt
