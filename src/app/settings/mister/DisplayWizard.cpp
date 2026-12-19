// Set up display: a wizard in plain words. First the screen (Full HD over HDMI, a CRT at 480 or 240 lines, or the full list), then only the
// questions that fit it, then the check and the save (SaveFlow.cpp). Each answer stages the MiSTer.ini values behind it; nothing is
// written until the check is confirmed. The values of the presets are those of docs/CRT.md and of the owner's own Full HD setup.

#include <functional>

#include "app/settings/mister/MisterPages.h"
#include "app/settings/system/SystemFlows.h"

namespace patsgui {
namespace mister {
namespace {

enum { kScreen = 0, kScaling, kClock, kSound, kHdr, kOutput, kStandard, kSog, kWarning };
enum class Mode { Hdmi, Crt480, Crt240 };

// One answer: its words and the settings it stages. A null value means "unset" (MiSTer's own default, which is what the answer says).
struct Set { const char *key; const char *value; };
struct Answer {
    const char *label, *detail;
    bool recommended;
    std::vector<Set> sets;
};
struct Question {
    const char *id;   // catalog id: settings.mister.wiz.<id>.title / headline / <n>.label / <n>.detail
    std::vector<Answer> answers;
    const char *note;   // a line under the list, or null
    ui::Tone noteTone;
};

const char *kCrt240Mode = "640,16,64,80,240,4,3,15,12587";   // docs/CRT.md: the NTSC line timing of a 240p picture

// The screen the MiSTer is connected to: the first page, and the presets.
const std::vector<Answer> &screens() {
    static const std::vector<Answer> a = {
        {"fullhd", "fullhd.detail", true, {{"video_mode", "8"}, {"direct_video", nullptr}}},
        {"crt480", "crt480.detail", false, {{"video_mode", "6"}, {"direct_video", nullptr}}},
        {"crt240", "crt240.detail", false, {{"video_mode", kCrt240Mode}, {"vga_scaler", "1"}}},
        {"list", "list.detail", false, {}},
    };
    return a;
}

const std::vector<Question> &questions() {
    static const std::vector<Question> q = {
        {"scaling", {{"sharp", "sharp.d", true, {{"vscale_mode", "1"}}}, {"fill", "fill.d", false, {{"vscale_mode", nullptr}}}, {"half", "half.d", false, {{"vscale_mode", "2"}}}}, nullptr, ui::Tone::Neutral},
        {"clock", {{"steady", "steady.d", true, {{"vsync_adjust", nullptr}}}, {"match", "match.d", false, {{"vsync_adjust", "1"}}}, {"low", "low.d", false, {{"vsync_adjust", "2"}}}}, "clock.note", ui::Tone::Neutral},
        {"sound", {{"k48", "k48.d", true, {{"hdmi_audio_96k", nullptr}}}, {"k96", "k96.d", false, {{"hdmi_audio_96k", "1"}}}}, "sound.note", ui::Tone::Warning},
        {"hdr", {{"off", "off.d", true, {{"hdr", nullptr}}}, {"hlg", "hlg.d", false, {{"hdr", "1"}}}, {"p3", "p3.d", false, {{"hdr", "2"}}}}, "hdr.note", ui::Tone::Warning},
        {"output", {{"rgb", "rgb.d", false, {{"vga_mode", nullptr}, {"composite_sync", "1"}, {"vga_sog", nullptr}}},
                    {"vga", "vga.d", false, {{"vga_mode", nullptr}, {"composite_sync", nullptr}, {"vga_sog", nullptr}}},
                    {"composite", "composite.d", true, {{"vga_mode", "cvbs"}, {"composite_sync", "1"}, {"vga_sog", nullptr}}},
                    {"svideo", "svideo.d", false, {{"vga_mode", "svideo"}, {"composite_sync", "1"}, {"vga_sog", nullptr}}},
                    {"component", "component.d", false, {{"vga_mode", "ypbpr"}, {"composite_sync", nullptr}}}}, nullptr, ui::Tone::Neutral},
        {"standard", {{"ntsc", "ntsc.d", true, {{"ntsc_mode", nullptr}}}, {"pal60", "pal60.d", false, {{"ntsc_mode", "1"}}}, {"palm", "palm.d", false, {{"ntsc_mode", "2"}}}}, nullptr, ui::Tone::Neutral},
        {"sog", {{"onGreen", "onGreen.d", true, {{"vga_sog", "1"}}}, {"separate", "separate.d", false, {{"vga_sog", nullptr}}}}, "sog.note", ui::Tone::Neutral},
    };
    return q;
}

struct Flow {
    StatePtr state;
    Mode mode = Mode::Hdmi;
    ui::ChooseList list{ui::ChooseMode::Single};
    std::string vgaChoice = "rgb";
};
using FlowPtr = std::shared_ptr<Flow>;

ui::Text key(const std::string &k) { return ui::Text::key(k.c_str()); }
std::string wiz(const std::string &id, const std::string &part) { return "settings.mister.wiz." + id + "." + part; }

void apply(State &s, const Answer &a) {
    for (const Set &x : a.sets) {
        if (x.value) s.stage(x.key, x.value);
        else s.stageUnset(x.key);
    }
}

// An answer is "in use" when everything it sets already is that way (unset = not in the file or staged out).
bool inUse(const State &s, const Answer &a) {
    if (a.sets.empty()) return false;
    for (const Set &x : a.sets) {
        std::string v;
        const bool set = s.effective(x.key, v);
        if (x.value ? !(set && v == x.value) : set) return false;
    }
    return true;
}

std::vector<ui::ChooseItem> itemsFor(const State &s, const std::vector<Answer> &answers, const std::string &id) {
    std::vector<ui::ChooseItem> items;
    for (size_t i = 0; i < answers.size(); ++i) {
        ui::ChooseItem item;
        item.title = key(wiz(id, answers[i].label) + ".t");
        item.detail = key(wiz(id, answers[i].detail));
        item.checked = inUse(s, answers[i]);
        if (answers[i].recommended) item.status = key("settings.mister.wiz.recommended");
        items.push_back(item);
    }
    return items;
}

void select(ui::ChooseList &list, const std::vector<ui::ChooseItem> &items, const std::vector<Answer> &answers) {
    list.setItems(items);
    int at = 0;
    bool found = false;
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].checked) { at = int(i); found = true; }
    if (!found)
        for (size_t i = 0; i < answers.size(); ++i)
            if (answers[i].recommended) at = int(i);
    list.setCursor(at);
}

// The page after a question, for the path the screen choice started.
ui::PageId after(const Flow &f, int question) {
    switch (f.mode) {
        case Mode::Hdmi:
            return question == kScaling ? kClock : question == kClock ? kSound : question == kSound ? kHdr : kReviewFirst;
        case Mode::Crt480:
            return kReviewFirst;
        case Mode::Crt240: {
            if (question == kOutput) {
                std::string v;
                const bool set = f.state->effective("vga_mode", v);
                if (set && v == "ypbpr") return kSog;
                return set && (v == "cvbs" || v == "svideo") ? kStandard : kReviewFirst;
            }
            return kReviewFirst;
        }
    }
    return kReviewFirst;
}

std::unique_ptr<ui::FnPage> questionPage(const FlowPtr &f, int pageId, const Question &q, WizardFlowPage *self) {
    (void)self;
    std::unique_ptr<ui::FnPage> page(new ui::FnPage(ui::WizardPage::Kind::Step, key(wiz(q.id, "title"))));
    page->onEnter = [f, q](ui::Wizard &) { select(f->list, itemsFor(*f->state, q.answers, q.id), q.answers); };
    page->onDraw = [f, q](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        sysflow::Line note;
        if (q.note) { note.tone = q.noteTone; note.text = key(wiz(q.id, "note")); }
        sysflow::drawHeadlineChoose(p, t, body, key(wiz(q.id, "headline")), f->list, note);
    };
    page->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::A, "hint.continue", true)};
    };
    page->onEvent = [f, q, pageId](ui::WizardEvent e, ui::Wizard &w) {
        if (f->list.handle(e) != ui::ChooseOutcome::Chosen) return;
        const int at = f->list.cursor();
        if (at < 0 || at >= int(q.answers.size())) return;
        apply(*f->state, q.answers[size_t(at)]);
        w.go(after(*f, pageId));
    };
    return page;
}

}  // namespace

void openDisplayWizard(const StatePtr &state, PageStack &pages) {
    state->setSection("");   // the wizard sets the global [MiSTer] values, whatever section All settings left behind
    FlowPtr f = std::make_shared<Flow>();
    f->state = state;
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(ui::WizardFrame::Medium));
    WizardFlowPage *self = flow.get();

    // ---- Your screen
    std::unique_ptr<ui::FnPage> screen(new ui::FnPage(ui::WizardPage::Kind::Step, key("settings.mister.wiz.screen.title")));
    screen->onEnter = [f](ui::Wizard &) {
        std::vector<ui::ChooseItem> items = itemsFor(*f->state, screens(), "screen");
        f->list.setItems(items);
        int at = 0;
        for (size_t i = 0; i < items.size(); ++i) if (items[i].checked) at = int(i);
        f->list.setCursor(at);
    };
    screen->onDraw = [f](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        sysflow::drawHeadlineChoose(p, t, body, key("settings.mister.wiz.screen.headline"), f->list, sysflow::Line());
    };
    screen->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::A, "hint.continue", true)};
    };
    screen->onBack = [] { return ui::kClose; };
    screen->onEvent = [f, self](ui::WizardEvent e, ui::Wizard &w) {
        if (f->list.handle(e) != ui::ChooseOutcome::Chosen) return;
        const int at = f->list.cursor();
        if (at < 0 || at >= int(screens().size())) return;
        if (at == 3) {   // the full list instead
            self->handOff(makeGroupsPage(f->state));
            return;
        }
        apply(*f->state, screens()[size_t(at)]);
        f->mode = at == 0 ? Mode::Hdmi : at == 1 ? Mode::Crt480 : Mode::Crt240;
        w.go(f->mode == Mode::Crt240 ? kOutput : kScaling);
    };
    flow->add(kScreen, std::move(screen));
    flow->add(kWarning, makeWarningPage([](ui::Wizard &w) { w.go(kScreen); }));

    const std::vector<Question> &q = questions();
    flow->add(kScaling, questionPage(f, kScaling, q[0], self));
    flow->add(kClock, questionPage(f, kClock, q[1], self));
    flow->add(kSound, questionPage(f, kSound, q[2], self));
    flow->add(kHdr, questionPage(f, kHdr, q[3], self));
    flow->add(kOutput, questionPage(f, kOutput, q[4], self));
    flow->add(kStandard, questionPage(f, kStandard, q[5], self));
    flow->add(kSog, questionPage(f, kSog, q[6], self));
    addSavePages(*flow, state);
    WizardFlowPage::launch(pages, std::move(flow), kWarning);
}

namespace {

void reg(ui::Catalog &c, const std::string &id, const std::string &part, const char *english) { c.set(wiz(id, part), english); }

}  // namespace

void registerDisplayWizardStrings(ui::Catalog &c) {
    c.set("settings.mister.wiz.recommended", "Recommended");
    reg(c, "screen", "title", "Your screen");
    reg(c, "screen", "headline", "What is the MiSTer connected to?");
    reg(c, "screen", "fullhd.t", "Full HD television or monitor (HDMI)");
    reg(c, "screen", "fullhd.detail", "1920x1080. The usual choice.");
    reg(c, "screen", "crt480.t", "CRT, 480 lines");
    reg(c, "screen", "crt480.detail", "640x480 for a monitor, or a television through a converter. Experimental.");
    reg(c, "screen", "crt240.t", "CRT, 240 lines");
    reg(c, "screen", "crt240.detail", "15 kHz on the analog output. Experimental.");
    reg(c, "screen", "list.t", "Keep my settings, show the list");
    reg(c, "screen", "list.detail", "Open All settings instead.");

    reg(c, "scaling", "title", "Scaling");
    reg(c, "scaling", "headline", "How should the picture fill the screen?");
    reg(c, "scaling", "sharp.t", "Sharp pixels");
    reg(c, "scaling", "sharp.d", "Whole-number sizes only. Black bars above and below when it does not fit.");
    reg(c, "scaling", "fill.t", "Fill the screen");
    reg(c, "scaling", "fill.d", "Stretches to the screen height. Pixels can look uneven.");
    reg(c, "scaling", "half.t", "Sharp, with half steps");
    reg(c, "scaling", "half.d", "Allows 1.5x as well. Fewer black bars, still mostly even.");

    reg(c, "clock", "title", "Screen clock");
    reg(c, "clock", "headline", "How should the MiSTer time the picture?");
    reg(c, "clock", "steady.t", "Steady");
    reg(c, "clock", "steady.d", "The television keeps one picture mode. It does not go dark when a game changes its picture size.");
    reg(c, "clock", "match.t", "Match each game");
    reg(c, "clock", "match.d", "Smoother motion. Some televisions go dark for a moment when a game starts.");
    reg(c, "clock", "low.t", "Lowest delay");
    reg(c, "clock", "low.d", "Least input delay. Some televisions flicker or tear.");
    reg(c, "clock", "note", "You can change this later in All settings.");

    reg(c, "sound", "title", "Sound");
    reg(c, "sound", "headline", "Which sound quality should HDMI use?");
    reg(c, "sound", "k48.t", "48 kHz");
    reg(c, "sound", "k48.d", "Works with every television and receiver.");
    reg(c, "sound", "k96.t", "96 kHz");
    reg(c, "sound", "k96.d", "Higher quality. Some televisions and receivers stay silent.");
    reg(c, "sound", "note", "No sound after the restart? Undo, and choose 48 kHz.");

    reg(c, "hdr", "title", "HDR");
    reg(c, "hdr", "headline", "Does your television show HDR?");
    reg(c, "hdr", "off.t", "Off");
    reg(c, "hdr", "off.d", "Normal picture. Choose this if you are not sure.");
    reg(c, "hdr", "hlg.t", "HLG");
    reg(c, "hdr", "hlg.d", "Brighter highlights on a television with HDR. Colors can look different.");
    reg(c, "hdr", "p3.t", "DCI-P3");
    reg(c, "hdr", "p3.d", "Wider colors. Turn saturation down to about 80 if they look too strong.");
    reg(c, "hdr", "note", "If the picture goes dark or the colors look wrong after the restart, undo and choose Off.");

    reg(c, "output", "title", "Output");
    reg(c, "output", "headline", "Which connection does your CRT use?");
    reg(c, "output", "rgb.t", "RGB (SCART)");
    reg(c, "output", "rgb.d", "Best picture. Needs the analog board and a SCART cable.");
    reg(c, "output", "vga.t", "VGA monitor (RGB, separate sync)");
    reg(c, "output", "vga.d", "For a monitor on the VGA plug. It has to accept the signal this mode sends.");
    reg(c, "output", "composite.t", "Composite");
    reg(c, "output", "composite.d", "One yellow plug. Black and white on some televisions.");
    reg(c, "output", "svideo.t", "S-Video");
    reg(c, "output", "svideo.d", "Separate color and brightness. Sharper than composite.");
    reg(c, "output", "component.t", "Component (YPbPr)");
    reg(c, "output", "component.d", "Three plugs, for a television with component input.");

    reg(c, "sog", "title", "Sync signal");
    reg(c, "sog", "headline", "How does your television get its sync?");
    reg(c, "sog", "onGreen.t", "On the green wire");
    reg(c, "sog", "onGreen.d", "The usual way for component input. Needs the analog board v6.0 or newer.");
    reg(c, "sog", "separate.t", "Separate");
    reg(c, "sog", "separate.d", "Choose this if the picture rolls or stays black with the other choice.");
    reg(c, "sog", "note", "You can change this later in All settings.");

    reg(c, "standard", "title", "Color standard");
    reg(c, "standard", "headline", "Which standard does your television use?");
    reg(c, "standard", "ntsc.t", "NTSC");
    reg(c, "standard", "ntsc.d", "Most games from Japan and North America. 60 Hz.");
    reg(c, "standard", "pal60.t", "PAL-60");
    reg(c, "standard", "pal60.d", "A PAL television that shows 60 Hz in color.");
    reg(c, "standard", "palm.t", "PAL-M");
    reg(c, "standard", "palm.d", "Brazilian PAL, 60 Hz.");
}

}  // namespace mister
}  // namespace patsgui
