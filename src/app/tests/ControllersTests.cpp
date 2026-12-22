// Controllers: the button mapping wizard and Bluetooth pairing (page ids: src/app/settings/controllers/ControllersFlows.cpp).
// Both open over the controllers list (one page under the flow). The raw-input flag is the one the host reads
// (ControllersService::setRawInputWanted): set while a Capture page that reads the pad is current, cleared on leaving it,
// when the flow ends and when the GUI closes.

#include "app/settings/controllers/PadLogic.h"
#include "app/tests/Generic.h"
#include "app/tests/Test.h"

namespace tt {
namespace {

enum { kOpen = 0, kCapture = 1, kSave = 2, kDone = 3 };                                     // button mapping
enum { kIntro = 0, kScan = 1, kFound = 2, kTimeout = 3, kBtFailed = 4, kNone = 5 };         // Bluetooth
using K = ui::HintKey;

struct PadRig : Rig {
    void mapping() { openPage("controllers/wizard"); setBase(1); }
    void bluetooth() { openPage("controllers/bluetooth"); setBase(1); }
    void tap(const char *keys, float seconds = 0.4f) {   // a button press on the pad itself
        set("controllers.script", "none");
        set("controllers.pad.keys", keys);
        wait(seconds);
        set("controllers.pad.keys", "");
        wait(0.3f);
    }
    bool flowOpen() { return stack().size() > 1; }      // the list stays under the flow
};

void expectTone(Rig &r, ui::Tone tone, const char *what) {
    ui::WizardResult *res = r.result();
    CHECK_MSG(res != nullptr, std::string(what) + ": not a Result page (page " + std::to_string(r.id()) + ")");
    if (res) CHECK_MSG(res->tone == tone, std::string(what) + ": wrong tone");
}

// ================================================================================================ button mapping

// An arcade encoder (DragonRise, 0079:0006) reports its lever as ABS_X / ABS_Y with a digital 0..255 range and nothing on the hat: the four D-pad
// steps must take it, as Main_MiSTer does (KEY_EMU + (axis << 1) + 0 minimum / 1 maximum).
namespace axisLever {
using namespace patsgui::controllers;

PadSnapshot lever() {
    PadSnapshot s;
    s.connected = true;
    for (int i = 0; i < 2; ++i) { s.axes[i].present = true; s.axes[i].minimum = 0; s.axes[i].maximum = 255; s.axes[i].value = 127; }
    return s;
}
void run(MappingWizard &w, const PadSnapshot &s, int frames = 3) { for (int i = 0; i < frames; ++i) w.update(0.05f, true, s); }
void startAnswered(MappingWizard &w, PadSnapshot &s) {
    w.begin(Slots{}, s);
    w.confirmOpening(s);
    run(w, s);
    s.keys.set(0x13b);   // BTN_START answers step 0
    run(w, s, 2);
    s.keys.reset();
    run(w, s, 10);       // let go: the next step is armed
}
}  // namespace axisLever

TEST(input_test_leaves_on_a_held_start_of_a_generic_pad) {
    using namespace patsgui::controllers;
    PadSnapshot s;
    s.connected = true;
    s.genericPad = true;
    s.keys.set(0x127);                    // BTN_TRIGGER + 7, as the pad sends it
    s.logicalKeys.set(code::kBtnStart);   // what the host maps it to
    InputTestLogic l;
    l.begin(s);
    InputTestLogic::Outcome o = InputTestLogic::Outcome::Running;
    float t = 0.0f;
    for (; t < 4.5f; t += 0.1f) o = l.update(0.1f, s);
    CHECK(o == InputTestLogic::Outcome::Running);   // not yet: five seconds
    bool exited = false;
    for (; t < 5.3f; t += 0.1f)
        if (l.update(0.1f, s) == InputTestLogic::Outcome::Exit) exited = true;   // the hold restarts after it, so catch the one Exit
    CHECK(exited);
    PadSnapshot other = s;                // a button that is not Start keeps the test open
    other.logicalKeys.reset();
    other.logicalKeys.set(code::kBtnSouth);
    InputTestLogic m;
    m.begin(other);
    o = InputTestLogic::Outcome::Running;
    for (int i = 0; i < 80; ++i) o = m.update(0.1f, other);
    CHECK(o == InputTestLogic::Outcome::Running);
}

// The input test's side panels: what a pad sends (a history of presses) and what it says it has (code ranges).
TEST(input_test_names_the_raw_codes) {
    using namespace patsgui::controllers;
    CHECK_EQ(rawCodeName(0x136), std::string("BTN_TL"));
    CHECK_EQ(rawCodeName(0x132), std::string("BTN_C"));          // the gap an Xbox pad leaves and a compact numbering fills
    CHECK_EQ(rawCodeName(code::kBtnDpadUp), std::string("BTN_DPAD_UP"));
    CHECK_EQ(rawCodeName(0x12c), std::string("0x12c"));          // no kernel name: the number
    CHECK_EQ(rawCodeHex(0x136), std::string("0x136"));
}

TEST(input_test_lists_the_buttons_a_pad_reports_as_ranges) {
    using namespace patsgui::controllers;
    PadSnapshot s;
    CHECK(reportedRanges(s).empty());
    for (int c = 0x130; c <= 0x139; ++c) s.reported.set(size_t(c));   // a compact Bluetooth numbering: no gaps, no Home
    std::vector<CodeRange> r = reportedRanges(s);
    CHECK_EQ(int(r.size()), 1);
    CHECK_EQ(int(r[0].first), 0x130);
    CHECK_EQ(int(r[0].last), 0x139);
    s.reported.set(0x13b);                                            // a lone code
    for (int c = 0x220; c <= 0x223; ++c) s.reported.set(size_t(c));
    r = reportedRanges(s);
    CHECK_EQ(int(r.size()), 3);
    CHECK_EQ(int(r[1].first), 0x13b);
    CHECK_EQ(int(r[1].last), 0x13b);
    CHECK_EQ(int(r[2].first), 0x220);
    CHECK_EQ(int(r[2].last), 0x223);
}

TEST(input_test_keeps_a_history_of_presses_newest_first) {
    using namespace patsgui::controllers;
    PadSnapshot s;
    s.connected = true;
    s.keys.set(0x130);                                                // held when the test opens: not a press
    PressHistory h;
    h.begin(s);
    CHECK(!h.update(0.5f, s));
    CHECK(h.entries().empty());
    s.keys.set(0x136);                                                // a press at 1.0 s
    CHECK(h.update(0.5f, s));
    CHECK(!h.update(0.5f, s));                                        // still held: one entry only
    s.keys.reset(0x136);
    CHECK(!h.update(0.5f, s));
    s.keys.set(0x137);                                                // another one at 2.5 s
    CHECK(h.update(0.5f, s));
    CHECK_EQ(int(h.entries().size()), 2);
    CHECK_EQ(int(h.entries()[0].code), 0x137);                        // newest first
    CHECK(h.entries()[0].seconds > 2.4f && h.entries()[0].seconds < 2.6f);
    CHECK_EQ(int(h.entries()[1].code), 0x136);
    for (int i = 0; i < 40; ++i) {                                    // the list is bounded
        s.keys.reset(0x137);
        h.update(0.1f, s);
        s.keys.set(0x137);
        h.update(0.1f, s);
    }
    CHECK_EQ(int(h.entries().size()), int(PressHistory::kMax));
}

// The Konami code (hidden developer mode): Up Up Down Down Left Right Left Right B A, each press once.
TEST(konami_code_is_taken_from_the_pad) {
    using namespace patsgui::controllers;
    PadSnapshot s;
    s.connected = true;
    auto press = [&](uint16_t key, KonamiCode &k) {
        s.keys.set(key);
        const bool done = k.update(s);
        s.keys.reset(key);
        k.update(s);
        return done;
    };
    const uint16_t seq[10] = {code::kBtnDpadUp, code::kBtnDpadUp, code::kBtnDpadDown, code::kBtnDpadDown, code::kBtnDpadLeft,
                              code::kBtnDpadRight, code::kBtnDpadLeft, code::kBtnDpadRight, code::kBtnEast, code::kBtnSouth};
    KonamiCode k;
    for (int i = 0; i < 10; ++i) CHECK_EQ(press(seq[i], k), i == 9);
    KonamiCode wrong;                                                 // a wrong button starts over
    for (int i = 0; i < 5; ++i) press(seq[i], wrong);
    press(code::kBtnWest, wrong);
    bool done = false;
    for (int i = 5; i < 10; ++i) done = press(seq[i], wrong);
    CHECK(!done);
    KonamiCode held;                                                  // a held button counts once
    s.keys.set(code::kBtnDpadUp);
    for (int i = 0; i < 5; ++i) held.update(s);
    s.keys.reset(code::kBtnDpadUp);
    held.update(s);
    for (int i = 2; i < 10; ++i) done = press(seq[i], held);
    CHECK(!done);                                                     // the held Up counted once: the second Up is missing
    KonamiCode hat;                                                   // a hat D-pad works like the keys
    PadSnapshot h;
    h.connected = true;
    h.hats[1] = {true, 0, -1, 1};
    h.hats[0] = {true, 0, -1, 1};
    auto hatStep = [&](int hy, int hx) { h.hats[1].value = hy; h.hats[0].value = hx; const bool d = hat.update(h); h.hats[1].value = h.hats[0].value = 0; hat.update(h); return d; };
    hatStep(-1, 0); hatStep(-1, 0); hatStep(1, 0); hatStep(1, 0); hatStep(0, -1); hatStep(0, 1); hatStep(0, -1); hatStep(0, 1);
    h.keys.set(code::kBtnEast); hat.update(h); h.keys.reset(code::kBtnEast); hat.update(h);
    h.keys.set(code::kBtnSouth);
    CHECK(hat.update(h));
}

TEST(wizard_takes_the_directions_of_an_axis_lever) {
    using namespace axisLever;
    PadSnapshot s = lever();
    MappingWizard w;
    startAnswered(w, s);
    CHECK_EQ(int(w.index()), 1);                                    // Right
    s.axes[0].value = 255; run(w, s);                               // X to its maximum
    CHECK_EQ(int(w.index()), 2);
    s.axes[0].value = 127; run(w, s);
    s.axes[0].value = 0; run(w, s);                                 // X to its minimum: Left
    CHECK_EQ(int(w.index()), 3);
    s.axes[0].value = 127; run(w, s);
    s.axes[1].value = 255; run(w, s);                               // Y to its maximum: Down
    CHECK_EQ(int(w.index()), 4);
    s.axes[1].value = 127; run(w, s);
    s.axes[1].value = 0; run(w, s);                                 // Y to its minimum: Up
    CHECK_EQ(int(w.index()), 5);
    const uint32_t emu = code::kKeyEmu;
    CHECK_EQ(w.slots()[DpadRight], emu + 1);                        // ABS_X maximum
    CHECK_EQ(w.slots()[DpadLeft], emu + 0);                         // ABS_X minimum
    CHECK_EQ(w.slots()[DpadDown], emu + 3);                         // ABS_Y maximum
    CHECK_EQ(w.slots()[DpadUp], emu + 2);                           // ABS_Y minimum
}

TEST(wizard_does_not_ask_for_a_second_stick_the_pad_does_not_have) {
    using namespace axisLever;
    PadSnapshot s = lever();                 // ABS_X / ABS_Y only (an arcade encoder: RY has no range, RX and Z do not move)
    s.axes[3].present = true; s.axes[3].minimum = 0; s.axes[3].maximum = 255; s.axes[3].value = 127;   // RX advertised, unconnected
    s.axes[4].present = false;                                                                         // RY: no range
    MappingWizard w;
    startAnswered(w, s);
    // the four D-pad steps by the lever
    const int dir[4][2] = {{0, 255}, {0, 0}, {1, 255}, {1, 0}};
    for (const auto &d : dir) {
        s.axes[d[0]].value = d[1]; run(w, s);
        s.axes[d[0]].value = 127; run(w, s, 6);
    }
    // the seven button steps (B, A, Y, X, L, R, Select)
    for (int i = 0; i < 7; ++i) {
        s.keys.set(size_t(0x120 + i)); run(w, s, 2);
        s.keys.reset(); run(w, s, 6);
    }
    // the lever answered the D-pad with ABS_X / ABS_Y: that is the D-pad, so neither stick 1 nor stick 2 is asked: straight to the menu button
    CHECK(w.step().slot == -1);
    CHECK_EQ(int(w.step().isAxis), 0);
}

TEST(wizard_still_asks_for_a_stick_when_the_dpad_is_a_hat) {
    using namespace axisLever;
    PadSnapshot s = lever();                 // a real stick on ABS_X / ABS_Y and a D-pad on the hat
    s.hats[0].present = true; s.hats[0].minimum = -1; s.hats[0].maximum = 1;
    s.hats[1].present = true; s.hats[1].minimum = -1; s.hats[1].maximum = 1;
    MappingWizard w;
    startAnswered(w, s);
    const int hat[4][2] = {{0, 1}, {0, -1}, {1, 1}, {1, -1}};
    for (const auto &h : hat) {
        s.hats[h[0]].value = h[1]; run(w, s);
        s.hats[h[0]].value = 0; run(w, s, 6);
    }
    for (int i = 0; i < 7; ++i) {
        s.keys.set(size_t(0x120 + i)); run(w, s, 2);
        s.keys.reset(); run(w, s, 6);
    }
    CHECK_EQ(w.step().slot, int(Stick1X));   // the D-pad is a hat: ABS_X / ABS_Y are a stick and are asked
    s.axes[0].value = 255; run(w, s, 2);
    s.axes[0].value = 127; run(w, s, 6);
    CHECK_EQ(w.step().slot, int(Stick1Y));
}

TEST(wizard_asks_for_no_stick_at_all_when_the_pad_has_none) {
    using namespace axisLever;
    PadSnapshot s;                           // buttons and a hat only: no ABS_X / ABS_Y, no stick
    s.connected = true;
    s.hats[0].present = true; s.hats[0].minimum = -1; s.hats[0].maximum = 1;
    s.hats[1].present = true; s.hats[1].minimum = -1; s.hats[1].maximum = 1;
    MappingWizard w;
    startAnswered(w, s);
    const int hat[4][2] = {{0, 1}, {0, -1}, {1, 1}, {1, -1}};
    for (const auto &h : hat) {
        s.hats[h[0]].value = h[1]; run(w, s);
        s.hats[h[0]].value = 0; run(w, s, 6);
    }
    for (int i = 0; i < 7; ++i) {
        s.keys.set(size_t(0x120 + i)); run(w, s, 2);
        s.keys.reset(); run(w, s, 6);
    }
    CHECK(w.step().slot == -1);              // straight to the menu button: neither stick 1 nor stick 2 is asked
}

TEST(wizard_ignores_a_diagonal_and_a_lever_held_at_the_start_of_a_step) {
    using namespace axisLever;
    PadSnapshot s = lever();
    MappingWizard w;
    startAnswered(w, s);
    CHECK_EQ(int(w.index()), 1);
    s.axes[0].value = 255; s.axes[1].value = 0; run(w, s);          // right and up at once
    CHECK_EQ(int(w.index()), 1);
    s.axes[1].value = 127; run(w, s);                               // up opens first: the right that is still held answers nothing
    CHECK_EQ(int(w.index()), 1);
    s.axes[0].value = 127; run(w, s);                               // everything let go
    s.axes[0].value = 255; run(w, s);                               // a clean push right now answers
    CHECK_EQ(int(w.index()), 2);
    s.axes[0].value = 255; run(w, s, 5);                            // still held into the next step (Left): not an answer
    CHECK_EQ(int(w.index()), 2);
    s.axes[0].value = 127; run(w, s);                               // back at the centre: that is not a push left either
    CHECK_EQ(int(w.index()), 2);
    s.axes[0].value = 0; run(w, s);
    CHECK_EQ(int(w.index()), 3);
    CHECK_EQ(w.slots()[DpadLeft], code::kKeyEmu + 0);
}

// A pad with two real sticks: the stick clicks (L3 and R3, the v4 slots 34 and 35) are asked right after the sticks.
TEST(wizard_asks_for_the_stick_clicks_after_the_sticks) {
    using namespace axisLever;
    PadSnapshot s;
    s.connected = true;
    for (int i : {0, 1, 3, 4}) s.axes[i] = {true, 0, -32768, 32767};
    MappingWizard w;
    startAnswered(w, s);
    for (uint16_t k : {0x223, 0x222, 0x221, 0x220}) { s.keys.set(k); run(w, s, 2); s.keys.reset(); run(w, s, 6); }
    for (int i = 0; i < 7; ++i) { s.keys.set(size_t(0x120 + i)); run(w, s, 2); s.keys.reset(); run(w, s, 6); }
    for (int axis : {0, 1, 3, 4}) { s.axes[axis].value = 32767; run(w, s, 2); s.axes[axis].value = 0; run(w, s, 6); }
    CHECK_EQ(w.step().slot, int(L3));
    CHECK(w.step().highlight == PadHighlight::Stick1Press);
    s.keys.set(0x13d); run(w, s, 2); s.keys.reset(); run(w, s, 6);
    CHECK_EQ(w.step().slot, int(R3));
    CHECK(w.step().highlight == PadHighlight::Stick2Press);
    s.keys.set(0x13e); run(w, s, 2); s.keys.reset(); run(w, s, 6);
    CHECK_EQ(w.step().slot, -1);                                    // on to the menu button
    CHECK_EQ(w.slots()[L3], 0x13du);
    CHECK_EQ(w.slots()[R3], 0x13eu);
}

TEST(wizard_asks_only_for_the_click_of_a_stick_the_pad_has) {
    using namespace axisLever;
    PadSnapshot s;
    s.connected = true;
    for (int i : {0, 1}) s.axes[i] = {true, 0, -32768, 32767};     // one stick
    MappingWizard w;
    startAnswered(w, s);
    for (uint16_t k : {0x223, 0x222, 0x221, 0x220}) { s.keys.set(k); run(w, s, 2); s.keys.reset(); run(w, s, 6); }
    for (int i = 0; i < 7; ++i) { s.keys.set(size_t(0x120 + i)); run(w, s, 2); s.keys.reset(); run(w, s, 6); }
    for (int axis : {0, 1}) { s.axes[axis].value = 32767; run(w, s, 2); s.axes[axis].value = 0; run(w, s, 6); }
    CHECK_EQ(w.step().slot, int(L3));
    s.keys.set(0x13d); run(w, s, 2); s.keys.reset(); run(w, s, 6);
    CHECK_EQ(w.step().slot, -1);                                    // no second stick, so no R3
    CHECK_EQ(w.slots()[R3], 0u);
}

// The trigger steps: a trigger that is a button answers with its key code and no axis; one that is only an axis answers with KEY_EMU and
// fills the trigger axis slot (v4); a pad with neither is not asked.
template <class Wizard, class Snapshot>
static void answerUpTo(Wizard &w, Snapshot &s, int slot) {
    using namespace axisLever;
    uint16_t key = 0x120;
    for (int guard = 0; guard < 40 && w.step().slot != slot; ++guard) {
        s.keys.set(key++); run(w, s, 2); s.keys.reset(); run(w, s, 6);
    }
}

TEST(wizard_asks_for_the_triggers_and_records_a_trigger_axis) {
    using namespace axisLever;
    PadSnapshot s;
    s.connected = true;
    s.axes[2] = {true, 0, 0, 255};                                   // ABS_Z: left trigger, rests at the minimum
    s.axes[5] = {true, 0, 0, 255};
    MappingWizard w;
    startAnswered(w, s);
    answerUpTo(w, s, int(L2));
    CHECK_EQ(w.step().slot, int(L2));
    s.axes[2].value = 255; run(w, s, 2); s.axes[2].value = 0; run(w, s, 6);
    CHECK_EQ(w.slots()[L2], uint32_t(code::kKeyEmu + (2u << 1) + 1u));
    CHECK_EQ(w.slots()[TriggerAxisL2], uint32_t(2) | kFlagAnalog | kFlagTrigger);
    CHECK_EQ(w.step().slot, int(R2));
    s.axes[5].value = 255; run(w, s, 2); s.axes[5].value = 0; run(w, s, 6);
    CHECK_EQ(w.slots()[R2], uint32_t(code::kKeyEmu + (5u << 1) + 1u));
    CHECK_EQ(w.slots()[TriggerAxisR2], uint32_t(5) | kFlagAnalog | kFlagTrigger);
}

TEST(wizard_trigger_button_with_an_axis_keeps_the_key_code) {
    using namespace axisLever;
    PadSnapshot s;
    s.connected = true;
    s.reported.set(0x138); s.reported.set(0x139);
    s.axes[2] = {true, 0, 0, 255};
    MappingWizard w;
    startAnswered(w, s);
    answerUpTo(w, s, int(L2));
    s.keys.set(0x138); s.axes[2].value = 255; run(w, s, 2); s.keys.reset(); s.axes[2].value = 0; run(w, s, 6);
    CHECK_EQ(w.slots()[L2], uint32_t(0x138));
    CHECK_EQ(w.slots()[TriggerAxisL2], uint32_t(2) | kFlagAnalog | kFlagTrigger);
    CHECK_EQ(w.step().slot, int(R2));
    s.keys.set(0x139); run(w, s, 2); s.keys.reset(); run(w, s, 6);
    CHECK_EQ(w.slots()[R2], uint32_t(0x139));
    CHECK_EQ(w.slots()[TriggerAxisR2], 0u);                         // no axis moved: none recorded
}

TEST(wizard_skips_the_triggers_of_a_pad_without_any) {
    using namespace axisLever;
    PadSnapshot s;
    s.connected = true;
    MappingWizard w;
    startAnswered(w, s);
    answerUpTo(w, s, int(L2));
    CHECK(w.step().slot != int(L2) && w.step().slot != int(R2));
}

// The per-port mapping switch is the row after the controllers: A asks first, B changes nothing, A again changes the setting.
TEST(list_per_port_mapping_asks_before_it_changes) {
    PadRig r;
    r.openPage("controllers/list");
    r.set("controllers.history", "0");                              // no remembered controller: no "Clear controller history" row
    const size_t devices = r.ss.controllers.controllers().size();
    CHECK(devices > 0);
    std::string down;
    for (size_t i = 0; i < devices; ++i) down += (i ? ",down" : "down");
    r.keys(down);
    CHECK(!r.ss.controllers.uniqueMappingOn());
    r.keys("a");
    CHECK_EQ(r.depth(), size_t(2));                                 // the question is open
    CHECK(!r.ss.controllers.uniqueMappingOn());                     // and nothing is changed yet
    r.keys("b");
    CHECK_EQ(r.depth(), size_t(1));
    CHECK(!r.ss.controllers.uniqueMappingOn());
    r.keys("a,a");
    CHECK_EQ(r.depth(), size_t(1));
    CHECK(r.ss.controllers.uniqueMappingOn());
    r.keys("a,a");                                                  // and off again the same way
    CHECK(!r.ss.controllers.uniqueMappingOn());
}

// The controllers the GUI saw before follow the connected ones, greyed out; nothing that needs the pad works for them.
TEST(list_shows_remembered_controllers_after_the_connected_ones) {
    PadRig r;
    r.openPage("controllers/list");
    const std::vector<ControllerInfo> &rows = r.ss.controllers.controllers();
    CHECK_EQ(rows.size(), size_t(4));                               // two connected, two remembered
    CHECK(rows[0].connected && rows[1].connected);
    CHECK(!rows[2].connected && !rows[3].connected);
    r.keys("down,down");                                            // onto the first remembered controller
    r.keys("a");                                                    // no input test: it is not connected
    CHECK_EQ(r.depth(), size_t(1));
    r.keys("x");
    CHECK_EQ(r.depth(), size_t(1));
    r.keys("y");
    CHECK_EQ(r.depth(), size_t(1));                                 // no mapping flow either
    for (const HintView &h : r.hints()) CHECK(h.key == K::B);       // only "Back" is left
}

// A remembered controller that is connected again is listed once, with the connected ones.
TEST(list_lists_a_reconnected_controller_once) {
    PadRig r;
    r.set("controllers.pads", "1");
    r.ss.controllers.history.push_back(r.ss.controllers.listDevices()[0]);   // pad A itself, remembered
    r.ss.controllers.history.back().connected = false;
    r.ss.controllers.refreshControllers();
    int sameId = 0;
    for (const ControllerInfo &c : r.ss.controllers.controllers())
        if (c.idstr == "045e_02a1") ++sameId;
    CHECK_EQ(sameId, 1);
}

TEST(list_clears_the_controller_history_after_asking) {
    PadRig r;
    r.openPage("controllers/list");
    const size_t all = r.ss.controllers.controllers().size();
    r.keys("down,down,down,down");                                  // the first row of "Settings": Clear controller history
    r.keys("a");
    CHECK_EQ(r.depth(), size_t(2));                                 // the question is open
    CHECK_EQ(r.ss.controllers.controllers().size(), all);           // nothing is changed yet
    r.keys("b");
    CHECK_EQ(r.depth(), size_t(1));
    CHECK_EQ(r.ss.controllers.controllers().size(), all);
    r.keys("a,a");
    CHECK_EQ(r.depth(), size_t(1));
    CHECK_EQ(r.ss.controllers.historyCleared, 1);
    CHECK_EQ(r.ss.controllers.controllers().size(), size_t(2));     // the connected ones stay
    for (const ControllerInfo &c : r.ss.controllers.controllers()) CHECK(c.connected);
}

// Start acts like A on the list, and it is sent when Start is released: leaving the input test by holding Start must not open it again.
TEST(input_test_left_by_holding_start_does_not_reopen_on_release) {
    PadRig r;
    r.openPage("controllers/list");
    r.keys("a");                                                    // the first controller: its input test
    CHECK_EQ(r.depth(), size_t(2));
    r.set("controllers.script", "none");
    r.set("controllers.pad.keys", "start");
    r.wait(5.5f);                                                   // held for the 5 seconds
    CHECK_EQ(r.depth(), size_t(1));                                 // back on the list
    r.set("controllers.pad.keys", "");
    r.keys("start");                                                // the release arrives as a Start press
    CHECK_EQ(r.depth(), size_t(1));                                 // still the list
    r.keys("start");                                                // a later Start works as A again
    CHECK_EQ(r.depth(), size_t(2));
}

TEST(mapping_open_and_cancel) {
    PadRig r;
    r.mapping();
    CHECK_EQ(r.id(), int(kOpen));
    CHECK_EQ(r.hintLine(), std::string("A Start | B Close"));
    CHECK(!r.rawInputWanted());
    CHECK(!r.padRawFlag());
    r.keys("b");
    CHECK(!r.flowOpen());                           // back on the list
    CHECK_EQ(r.stack().size(), size_t(1));
    CHECK_EQ(r.pads().mappingsWritten, 0);
    CHECK(!r.padRawFlag());
}

TEST(mapping_raw_input_follows_the_capture_page) {
    PadRig r;
    r.mapping();
    CHECK(!r.padRawFlag());
    r.keys("a");
    CHECK_EQ(r.id(), int(kCapture));
    CHECK(r.rawInputWanted());
    CHECK(r.padRawFlag());                          // the host stops translating the pad
    r.keys("b");                                    // B is not interpreted while capturing
    CHECK_EQ(r.id(), int(kCapture));
    CHECK(r.padRawFlag());
    // GUI closes while capturing: the flag is cleared
    r.guiCloses();
    CHECK(r.stack().empty());
    CHECK(!r.padRawFlag());
}

TEST(mapping_full_run_is_saved) {
    PadRig r;
    r.mapping();
    r.set("controllers.script", "wizard");          // the sample presses every button by itself once capturing starts
    r.keys("a");
    CHECK(r.padRawFlag());
    r.wait(12.0f);
    CHECK_EQ(r.id(), int(kDone));
    CHECK(!r.padRawFlag());                         // cleared on leaving the capture page
    CHECK(!r.rawInputWanted());
    expectTone(r, ui::Tone::Done, "mapping saved");
    CHECK_EQ(r.pads().mappingsWritten, 1);
    r.keys("a");
    CHECK(!r.flowOpen());
    CHECK(!r.padRawFlag());
}

TEST(mapping_hold_start_cancels_from_the_second_step_on) {
    PadRig r;
    r.mapping();
    r.keys("a");
    CHECK_EQ(r.id(), int(kCapture));
    CHECK(r.hasHint(K::Start));                     // the first step: Start is what it captures, so it is only the way on (no skip, no hold hint yet)
    CHECK_EQ(r.hintWord(K::Start), std::string("Continue"));
    r.tap("start");                                 // answers step 0
    CHECK(r.hasHint(K::Start));
    bool hold = false;
    for (const HintView &h : r.hints()) hold = hold || (h.hold && h.key == K::Start && h.word == "to cancel");
    CHECK_MSG(hold, "the second step does not list Hold Start to cancel: " + r.hintLine());
    r.set("controllers.pad.keys", "start");         // hold Start on the pad
    r.wait(2.0f);
    CHECK_EQ(r.id(), int(kCapture));                // not yet: 5 s
    r.wait(4.0f);
    CHECK_EQ(r.id(), int(kDone));
    expectTone(r, ui::Tone::Warning, "mapping cancelled");
    CHECK(r.result() && !r.result()->status.empty());
    CHECK_EQ(r.pads().mappingsWritten, 0);          // nothing saved
    CHECK(!r.padRawFlag());
    r.set("controllers.pad.keys", "");
    r.keys("a");
    CHECK(!r.flowOpen());
}

TEST(mapping_start_confirms_the_opening_page_and_then_answers_step_0) {
    // The owner pressed Start to begin (the opening page accepts it) and then "Press the button for START" did nothing: the button
    // that confirmed was still down when the wizard began and stayed "held at the start" for ever.
    PadRig r;
    r.mapping();
    r.set("controllers.script", "none");
    r.set("controllers.pad.keys", "start");         // Start is down ...
    r.wait(0.3f);
    r.keys("start");                                 // ... while it confirms the opening page
    CHECK_EQ(r.id(), int(kCapture));
    r.wait(0.3f);
    r.set("controllers.pad.keys", "");              // released
    r.wait(0.5f);
    ui::WizardPage *p = r.wpage();
    CHECK(p != nullptr);
    const std::string before = p ? p->progress() : "";
    r.tap("start");                                  // a new press answers step 0
    CHECK(p && p->progress() != before);
}

TEST(mapping_short_start_skips_the_step) {
    PadRig r;
    r.mapping();
    r.keys("a");
    r.tap("start");
    ui::WizardPage *p = r.wpage();
    CHECK(p != nullptr);
    const std::string before = p ? p->progress() : "";
    r.tap("start", 0.3f);                           // a short press skips this button
    CHECK_EQ(r.id(), int(kCapture));
    CHECK(p && p->progress() != before);
}

TEST(mapping_hold_start_scripted) {
    PadRig r;
    r.mapping();
    r.set("controllers.script", "wizard-abort");    // Start answers step 0, then is held for 7 s
    r.keys("a");
    r.wait(9.0f);
    CHECK_EQ(r.id(), int(kDone));
    expectTone(r, ui::Tone::Warning, "mapping cancelled by the hold");
    CHECK_EQ(r.pads().mappingsWritten, 0);
    CHECK(!r.padRawFlag());
}

TEST(mapping_pad_is_lost) {
    PadRig r;
    r.mapping();
    r.keys("a");
    r.tap("start");
    r.set("controllers.unplug", "0.5");
    r.wait(1.5f);
    CHECK_EQ(r.id(), int(kDone));
    expectTone(r, ui::Tone::Warning, "pad lost");
    CHECK_EQ(r.pads().mappingsWritten, 0);
    CHECK(!r.padRawFlag());
}

TEST(mapping_save_fails_then_try_again) {
    PadRig r;
    r.mapping();
    r.set("controllers.mapping.fail", "1");
    r.set("controllers.script", "wizard");
    r.keys("a");
    r.wait(12.0f);
    CHECK_EQ(r.id(), int(kDone));
    expectTone(r, ui::Tone::Error, "mapping save failed");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    CHECK_EQ(r.pads().mappingsWritten, 0);
    CHECK(!r.padRawFlag());                         // Try again only repeats the write: no capture again
    r.set("controllers.mapping.fail", "0");
    r.keys("a");
    r.wait(0.5f);
    CHECK_EQ(r.id(), int(kDone));
    expectTone(r, ui::Tone::Done, "mapping saved after retry");
    CHECK_EQ(r.pads().mappingsWritten, 1);
}

// ================================================================================================ Bluetooth

TEST(bluetooth_intro_and_cancel) {
    PadRig r;
    r.bluetooth();
    CHECK_EQ(r.id(), int(kIntro));
    CHECK_EQ(r.hintLine(), std::string("A Start | B Close"));
    r.keys("b");
    CHECK(!r.flowOpen());
    CHECK(!r.pads().scanning());
}

TEST(bluetooth_scan_and_cancel) {
    PadRig r;
    r.bluetooth();
    r.keys("a");
    CHECK_EQ(r.id(), int(kScan));
    CHECK(r.pads().scanning());
    CHECK(r.cancellableBusy());
    CHECK_EQ(r.hintWord(K::B), std::string("Cancel"));
    CHECK(!r.padRawFlag());                         // a scan does not capture the pad
    r.wait(2.0f);
    r.keys("b");
    CHECK(!r.flowOpen());
    CHECK(!r.pads().scanning());                    // btpair stopped
}

TEST(bluetooth_timeout) {
    PadRig r;
    r.set("controllers.bt.timeout", "3");
    r.bluetooth();
    r.keys("a");
    r.wait(2.5f);
    CHECK_EQ(r.id(), int(kScan));
    r.wait(1.0f);
    CHECK_EQ(r.id(), int(kTimeout));
    expectTone(r, ui::Tone::Warning, "bluetooth timeout");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    CHECK(!r.pads().scanning());
    r.keys("a");
    CHECK_EQ(r.id(), int(kIntro));                  // Try again: the start page
    r.keys("a");
    CHECK_EQ(r.id(), int(kScan));
    CHECK(r.pads().scanning());
    r.keys("b");
    CHECK(!r.flowOpen());
    CHECK(!r.pads().scanning());
}

TEST(bluetooth_found_and_hand_off_to_the_mapping) {
    PadRig r;
    r.set("controllers.bt.found", "1.5");
    r.bluetooth();
    r.keys("a");
    r.wait(2.5f);
    CHECK_EQ(r.id(), int(kFound));
    CHECK(!r.pads().scanning());
    CHECK_EQ(r.hintWord(K::A), std::string("Continue"));
    CHECK_EQ(r.hintWord(K::B), std::string("Later"));
    r.keys("a");                                    // hands off to the mapping wizard of the new pad
    CHECK_EQ(r.id(), int(kOpen));
    CHECK_EQ(r.stack().size(), size_t(2));          // the list, the mapping flow (the Bluetooth flow is gone)
    CHECK_EQ(r.hintLine(), std::string("A Start | B Close"));
    CHECK(!r.padRawFlag());
    r.keys("a");
    CHECK(r.padRawFlag());
    r.keys("b");                                    // not read while capturing
    CHECK(r.padRawFlag());
    r.guiCloses();
    CHECK(!r.padRawFlag());
    CHECK(r.stack().empty());
}

TEST(bluetooth_found_later) {
    PadRig r;
    r.set("controllers.bt.found", "1");
    r.bluetooth();
    r.keys("a,wait1.5");
    CHECK_EQ(r.id(), int(kFound));
    r.keys("b");
    CHECK(!r.flowOpen());
    CHECK(!r.pads().scanning());
}

TEST(bluetooth_cannot_start) {
    PadRig r;
    r.set("controllers.bt.start", "fail");
    r.bluetooth();
    r.keys("a");
    CHECK_EQ(r.id(), int(kBtFailed));
    expectTone(r, ui::Tone::Error, "btpair did not start");
    CHECK_EQ(r.hintWord(K::A), std::string("Try again"));
    r.keys("a");
    CHECK_EQ(r.id(), int(kIntro));
    r.set("controllers.bt.start", "ok");
    r.keys("a");
    CHECK_EQ(r.id(), int(kScan));
    r.keys("b");
    CHECK(!r.flowOpen());
}

TEST(bluetooth_no_adapter) {
    PadRig r;
    r.set("controllers.bluetooth", "none");
    r.bluetooth();
    CHECK_EQ(r.id(), int(kNone));
    CHECK_EQ(r.hintWord(K::AB), std::string("Done"));
    r.keys("a");
    CHECK(!r.flowOpen());
}

TEST(bluetooth_gui_closes_while_scanning) {
    PadRig r;
    r.bluetooth();
    r.keys("a,wait0.5");
    CHECK(r.pads().scanning());
    r.guiCloses();
    CHECK(r.stack().empty());
    CHECK(!r.pads().scanning());
}

}  // namespace
}  // namespace tt
