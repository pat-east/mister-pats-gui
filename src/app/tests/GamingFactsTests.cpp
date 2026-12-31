// The gaming facts of the developer mode: when one is due, the random order, and that the clock follows the screen.

#include <set>
#include <string>

#include "app/GamingFacts.h"
#include "app/tests/Test.h"
#include "ui-framework/kit/Primitives.h"

namespace tt {
namespace {

namespace facts = patsgui::gamingfacts;

double seconds = 0.0;
double testClock() { return seconds; }

// One frame with a process view on it: what that view is told to add.
std::string frame(bool developer = true) {
    facts::beginFrame(developer);
    const std::string note = ui::processNote();
    facts::endFrame();
    return note;
}

TEST(facts_rhythm) {
    CHECK_EQ(facts::turnAt(0.0), -1);
    CHECK_EQ(facts::turnAt(29.9), -1);
    CHECK_EQ(facts::turnAt(30.0), 0);
    CHECK_EQ(facts::turnAt(49.9), 0);
    CHECK_EQ(facts::turnAt(50.0), -1);   // ten seconds of rest
    CHECK_EQ(facts::turnAt(59.9), -1);
    CHECK_EQ(facts::turnAt(60.0), 1);
    CHECK_EQ(facts::turnAt(90.0), 2);
}

TEST(facts_enough_and_short) {
    CHECK(facts::count() >= 50 && facts::count() <= 100);
    std::set<std::string> seen;
    for (int i = 0; i < facts::count(); ++i) {
        CHECK(std::string(facts::fact(i)).size() <= 90);
        CHECK(seen.insert(facts::fact(i)).second);
    }
}

TEST(facts_shown_from_thirty_seconds_none_twice) {
    facts::setClock(testClock);
    seconds = 1000.0;
    CHECK_EQ(frame(), std::string());
    seconds += 29.0;
    CHECK_EQ(frame(), std::string());
    CHECK(!facts::changed());
    std::set<std::string> seen;
    for (int turn = 0; turn < 20; ++turn) {
        seconds = 1000.0 + facts::kFirst + turn * (facts::kShown + facts::kRest) + 1.0;
        CHECK(facts::changed());
        const std::string note = frame();
        CHECK(note.find("This takes some time, hang on!\nDid you know ... ") == 0);
        CHECK(seen.insert(note).second);
        seconds += facts::kShown - 2.0;
        CHECK_EQ(frame(), note);   // the same one for its whole time
        seconds += 3.0;
        CHECK_EQ(frame(), std::string());
    }
    facts::setClock(nullptr);
}

TEST(facts_only_in_developer_mode_and_per_process) {
    facts::setClock(testClock);
    seconds = 2000.0;
    CHECK_EQ(frame(false), std::string());
    CHECK(!ui::hasProcessNote());
    CHECK_EQ(frame(), std::string());
    seconds += 31.0;
    CHECK(!frame().empty());
    // a frame without a process view ends the process; the next one starts over
    facts::beginFrame(true);
    facts::endFrame();
    CHECK(!facts::changed());
    CHECK_EQ(frame(), std::string());
    frame(false);
    facts::setClock(nullptr);
}

}  // namespace
}  // namespace tt
