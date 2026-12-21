// "Set different box art": the picker in Game options. The sources answer one after the other, the covers appear as they arrive, A saves the chosen
// one and the picker closes with the game showing the new cover.

#include "app/BoxartPicker.h"
#include "app/SampleLibrary.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

using patsgui::BoxartPicker;
using patsgui::Event;
using patsgui::GameRef;
using patsgui::SampleLibrary;

void pass(SampleLibrary &lib, BoxartPicker &picker, float seconds) {
    for (float t = 0; t < seconds; t += 0.1f) { lib.update(0.1f); picker.update(0.1f); }
}

TEST(boxart_picker_collects_the_covers_and_saves_the_chosen_one) {
    SampleLibrary lib;
    BoxartPicker picker(lib);
    const GameRef game{"SNES", "7"};
    const uint64_t before = lib.revision();
    const patsgui::Art oldArt = lib.gameOptionsArt(game, patsgui::ArtSize::Detail);
    picker.open(game);
    CHECK(picker.isOpen());
    pass(lib, picker, 0.7f);
    CHECK_EQ(int(lib.boxartSearch().candidates.size()), 2);      // the first source has answered, the others still work
    CHECK(lib.boxartSearch().phase == patsgui::BoxartSearch::Phase::Searching);
    pass(lib, picker, 1.5f);
    CHECK_EQ(int(lib.boxartSearch().candidates.size()), 6);
    CHECK(lib.boxartSearch().phase == patsgui::BoxartSearch::Phase::Ready);
    picker.handle(Event::Right);
    picker.handle(Event::Right);
    picker.handle(Event::Confirm);                                // the third cover: saving starts, nothing else is taken meanwhile
    CHECK(lib.boxartSave() == patsgui::BoxartSave::Saving);
    CHECK(picker.isOpen());
    picker.handle(Event::Right);
    pass(lib, picker, 1.5f);
    CHECK(!picker.isOpen());                                      // saved: the picker is gone ...
    CHECK(lib.revision() != before);                              // ... and the library says something changed
    CHECK(lib.gameOptionsArt(game, patsgui::ArtSize::Detail).image.get() != oldArt.image.get());   // the game shows another cover
}

TEST(boxart_picker_back_ends_the_search_without_a_change) {
    SampleLibrary lib;
    BoxartPicker picker(lib);
    const GameRef game{"SNES", "7"};
    const patsgui::Art oldArt = lib.gameOptionsArt(game, patsgui::ArtSize::Detail);
    picker.open(game);
    pass(lib, picker, 0.3f);
    picker.handle(Event::Back);
    CHECK(!picker.isOpen());
    CHECK(lib.boxartSearch().candidates.empty());                 // the search was ended
    CHECK(lib.boxartSave() == patsgui::BoxartSave::Idle);
    CHECK(lib.gameOptionsArt(game, patsgui::ArtSize::Detail).image.get() == oldArt.image.get());
}

TEST(boxart_picker_with_nothing_found_saves_nothing) {
    SampleLibrary lib;
    BoxartPicker picker(lib);
    picker.open(GameRef{"SNES", "6"});                            // every sixth game has no other cover
    pass(lib, picker, 2.5f);
    CHECK(lib.boxartSearch().phase == patsgui::BoxartSearch::Phase::Ready);
    CHECK(lib.boxartSearch().candidates.empty());
    picker.handle(Event::Confirm);
    CHECK(lib.boxartSave() == patsgui::BoxartSave::Idle);
    CHECK(picker.isOpen());
    picker.handle(Event::Back);
    CHECK(!picker.isOpen());
}

TEST(boxart_row_is_in_game_options_only_when_a_source_can_offer_covers) {
    SampleLibrary lib;
    CHECK(lib.canChooseBoxart(GameRef{"SNES", "7"}));
    lib.setBoxartAvailable(false);
    CHECK(!lib.canChooseBoxart(GameRef{"SNES", "7"}));
}

}  // namespace
}  // namespace tt
