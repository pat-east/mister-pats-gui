// The ROM versions of a game: which one is preferred (an MSU-1 patched ROM, the owner's rule) and how the Game options show them.

#include "app/Library.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

TEST(msu_versions_are_recognised_by_their_file_name) {
    using patsgui::isMsuVersion;
    CHECK(isMsuVersion("/media/usb0/games/snes/Axelay (USA) (MSU1).zip"));
    CHECK(isMsuVersion("Axelay (USA) (MSU-1).sfc"));
    CHECK(isMsuVersion("Axelay (USA) [msu 1].zip"));
    CHECK(isMsuVersion("Super Metroid MSU_1 Edition.zip"));
    CHECK(isMsuVersion("Axelay (USA) (Msu1)"));
    CHECK(!isMsuVersion("/media/usb0/games/snes/Axelay (USA).zip"));
    CHECK(!isMsuVersion("Standard"));
    CHECK(!isMsuVersion("msu"));            // the letters alone are not the tag
    CHECK(!isMsuVersion("Mercenary MSU2"));
    CHECK(!isMsuVersion(""));
}

}  // namespace
}  // namespace tt
