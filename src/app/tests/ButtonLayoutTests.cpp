// The face-button layouts and the "right button confirms" swap: what is printed for the confirm and back roles, and that the
// positions of the pad diagram do not move.

#include "app/tests/Test.h"
#include "ui-framework/kit/Buttons.h"

namespace tt {
namespace {

using ui::ButtonLayout;
using ui::PadButton;

TEST(swap_layout_helpers) {
    CHECK(!ui::confirmOnRight(ButtonLayout::Xbox));
    CHECK(ui::confirmOnRight(ButtonLayout::NintendoSwapped));
    CHECK(ui::physicalLayout(ButtonLayout::PlayStationSwapped) == ButtonLayout::PlayStation);
    CHECK(ui::physicalLayout(ButtonLayout::Xbox) == ButtonLayout::Xbox);
    CHECK(ui::withConfirmOnRight(ButtonLayout::Nintendo, true) == ButtonLayout::NintendoSwapped);
    CHECK(ui::withConfirmOnRight(ButtonLayout::NintendoSwapped, false) == ButtonLayout::Nintendo);
    CHECK(ui::withConfirmOnRight(ButtonLayout::XboxSwapped, true) == ButtonLayout::XboxSwapped);
    CHECK_EQ(std::string(ui::buttonLayoutName(ButtonLayout::PlayStationSwapped)), std::string("playstation"));
}

TEST(swap_prints_the_other_button_for_the_two_roles) {
    // Xbox: the bottom button is A, the right one B. Swapped, confirm (role A) is the right button: it prints B.
    CHECK_EQ(ui::buttonName(ButtonLayout::Xbox, PadButton::A), std::string("A"));
    CHECK_EQ(ui::buttonName(ButtonLayout::XboxSwapped, PadButton::A), std::string("B"));
    CHECK_EQ(ui::buttonName(ButtonLayout::XboxSwapped, PadButton::B), std::string("A"));
    // Nintendo marks the bottom button B and the right one A.
    CHECK_EQ(ui::buttonName(ButtonLayout::Nintendo, PadButton::A), std::string("B"));
    CHECK_EQ(ui::buttonName(ButtonLayout::NintendoSwapped, PadButton::A), std::string("A"));
    CHECK_EQ(ui::buttonName(ButtonLayout::NintendoSwapped, PadButton::B), std::string("B"));
    // The other buttons do not move.
    CHECK_EQ(ui::buttonName(ButtonLayout::XboxSwapped, PadButton::X), std::string("X"));
    CHECK_EQ(ui::buttonName(ButtonLayout::PlayStationSwapped, PadButton::ShoulderLeft), std::string("L1"));
}

TEST(swap_follows_the_placeholders_in_texts) {
    CHECK_EQ(ui::formatButtons(ButtonLayout::Xbox, "{A} Confirm   {B} Back"), std::string("A Confirm   B Back"));
    CHECK_EQ(ui::formatButtons(ButtonLayout::XboxSwapped, "{A} Confirm   {B} Back"), std::string("B Confirm   A Back"));
    CHECK_EQ(ui::formatButtons(ButtonLayout::XboxSwapped, "{X} Favorite {START} Search"),
             std::string("X Favorite START Search"));
}

}  // namespace
}  // namespace tt
