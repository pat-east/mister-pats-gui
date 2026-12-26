// The continue button in a wizard's title row (issue #11): Up from the top of a page moves the cursor to it, A presses it, Down goes back.
// Framework behaviour, driven with a bare Wizard (no screen).

#include <memory>

#include "app/tests/Test.h"
#include "ui-framework/kit/Text.h"
#include "ui-framework/kit/Wizard.h"

namespace tt {
namespace {

struct Bench {
    ui::Wizard wizard;
    ui::FnPage *page = nullptr;
    int confirms = 0, starts = 0;
    bool ready = true;
    bool upMoves = false;   // the page has a cursor that moves on Up (a list that is not at its top)
    explicit Bench(ui::HintKey key) {
        ui::registerFrameworkStrings();
        std::unique_ptr<ui::FnPage> p(new ui::FnPage(ui::WizardPage::Kind::Step, ui::Text::data("Step")));
        p->continueKey_ = key;
        p->onEvent = [this](ui::WizardEvent e, ui::Wizard &) {
            if (e == ui::WizardEvent::Confirm) ++confirms;
            if (e == ui::WizardEvent::Start) ++starts;
            if (e == ui::WizardEvent::Up && upMoves) ui::wizardNoteMoved();
        };
        p->onCanContinue = [this](ui::Text &) { return ready; };
        page = wizard.add(0, std::move(p));
        wizard.open(0);
    }
    bool aHintIsContinue() {
        for (const ui::Hint &h : wizard.hints())
            if (h.key == ui::HintKey::A && h.action.str() == "Continue") return true;
        return false;
    }
};

TEST(wizard_button_up_at_the_top_focuses_it_and_a_continues) {
    Bench b(ui::HintKey::A);
    b.wizard.handle(ui::WizardEvent::Up);   // nothing moved: the button
    CHECK_EQ(b.confirms, 0);
    b.wizard.handle(ui::WizardEvent::Confirm);   // A on the button continues (the page gets the A it would get anyway)
    CHECK_EQ(b.confirms, 1);
}

TEST(wizard_button_start_pages_continue_with_a_on_the_button) {
    Bench b(ui::HintKey::Start);
    b.wizard.handle(ui::WizardEvent::Confirm);   // A on the page: the page's own use of A, not the button
    CHECK_EQ(b.starts, 0);
    b.confirms = 0;
    b.wizard.handle(ui::WizardEvent::Up);
    CHECK(b.aHintIsContinue());                   // the bar now says A continues
    b.wizard.handle(ui::WizardEvent::Confirm);
    CHECK_EQ(b.starts, 1);                        // the page got Start
    CHECK_EQ(b.confirms, 0);
}

TEST(wizard_button_down_returns_to_the_page) {
    Bench b(ui::HintKey::Start);
    b.wizard.handle(ui::WizardEvent::Up);
    b.wizard.handle(ui::WizardEvent::Down);
    CHECK(!b.aHintIsContinue());
    b.wizard.handle(ui::WizardEvent::Confirm);
    CHECK_EQ(b.confirms, 1);                      // A is the page's again
    CHECK_EQ(b.starts, 0);
}

TEST(wizard_button_up_that_moves_the_page_does_not_focus_it) {
    Bench b(ui::HintKey::Start);
    b.upMoves = true;
    b.wizard.handle(ui::WizardEvent::Up);
    CHECK(!b.aHintIsContinue());
}

TEST(wizard_button_not_reachable_while_the_page_cannot_continue) {
    Bench b(ui::HintKey::Start);
    b.ready = false;
    b.wizard.handle(ui::WizardEvent::Up);
    b.ready = true;
    CHECK(!b.aHintIsContinue());
}

}  // namespace
}  // namespace tt
