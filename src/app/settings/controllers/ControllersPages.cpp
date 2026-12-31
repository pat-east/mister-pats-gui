#include "app/settings/controllers/ControllersPages.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app/Library.h"
#include "app/settings/StandardPages.h"
#include "app/settings/controllers/PadDiagram.h"
#include "app/settings/controllers/PadLogic.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Primitives.h"

namespace patsgui {
namespace controllers {

namespace {

using ui::Rect;

std::string tr(const char *key) { return ui::Text::key(key).str(); }
std::string whole(float v) { return std::to_string(long(std::lround(v))); }   // "%.0f"

std::string hex4(int v) {
    char b[16];
    std::snprintf(b, sizeof(b), "%04x", unsigned(v) & 0xFFFFu);
    return b;
}

// Classic's showError("Could not save", ...) / showError("Could not start", ...): an Error page with Classic's words.
void pushError(PageStack &stack, const char *titleKey, const char *bodyKey) {
    ResultSpec spec;
    spec.kind = ResultSpec::Error;
    spec.title = ui::Text::key(titleKey);
    spec.body = ui::Text::key(bodyKey);
    stack.push(std::unique_ptr<SettingsPage>(new ResultPage(spec)));
}

ui::Rect drawHeader(ui::Painter &p, const ui::Theme &t, const Rect &content, const std::string &title, const ui::Text &info = ui::Text()) {
    ui::PageHeaderSpec header;
    header.title = ui::Text::data(title);
    header.info = info;
    return ui::drawPageHeader(p, t, content, header);
}

bool sameSnapshot(const PadSnapshot &a, const PadSnapshot &b) {
    if (a.connected != b.connected || a.keys != b.keys || a.logicalKeys != b.logicalKeys || a.genericPad != b.genericPad ||
        a.axisDirX != b.axisDirX || a.axisDirY != b.axisDirY)
        return false;
    for (int i = 0; i < 6; ++i)
        if (a.axes[i].present != b.axes[i].present || a.axes[i].value != b.axes[i].value) return false;
    for (int i = 0; i < 8; ++i)
        if (a.hats[i].present != b.hats[i].present || a.hats[i].value != b.hats[i].value) return false;
    return true;
}

// ------------------------------------------------------------------------------------------------ list

// Classic: Mode::List (renderList, handleListAction). Since 0.10.12 the controllers the GUI saw before follow the connected ones,
// greyed out ("Not connected"): only their facts show, test, deadzone and button mapping need the pad.
class ListPage : public SettingsPage {
public:
    ListPage(ControllersService &s, std::shared_ptr<ListFlow> flow) : svc_(s), flow_(std::move(flow)) {
        bluetooth_ = svc_.bluetoothAvailable();   // sampled when the screen opens (refresh())
    }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    void draw(ui::Painter &p, const ui::Theme &t, const Rect &content) override {
        const std::vector<ControllerInfo> &rows = svc_.controllers();
        const int connected = connectedCount();
        const Rect body = drawHeader(p, t, content, tr("settings.controllers.list.title"),
                                     connected == 0 ? ui::Text() : ui::Text::data(ui::format(connected == 1 ? "settings.controllers.list.count1" : "settings.controllers.list.count",
                                                                                              {std::to_string(connected)})));
        if (rows.empty() && !bluetooth_) {   // nothing to choose: why, and what to do (the same panel as every empty page)
            ui::EmptyPageSpec spec;
            spec.title = ui::Text::key("settings.controllers.list.empty");
            spec.why = ui::Text::key("settings.controllers.list.empty.why");
            spec.next = ui::Text::key("settings.controllers.list.empty.next");
            ui::drawEmptyPage(p, t, body, spec);
            return;
        }
        clamp();
        const int listWidth = std::min(body.w * 45 / 100, t.px(560));
        const Rect list{body.x, body.y, listWidth, body.h};
        const Rect detail{list.right() + t.gap(), body.y, body.w - listWidth - t.gap(), body.h};

        layout_.configure({list.x, list.y, std::max(0, list.w - ui::scrollbarGutter(t)), list.h}, ui::listItemFrameHeight(t, false), ui::listItemPitch(t, false));
        const std::vector<Row> shown = displayRows();
        const int count = int(shown.size());
        const int first = displayRow(shown, flow_->cursor);
        if (first > 0 && shown[size_t(first - 1)].heading != Heading::None) layout_.ensureVisible(first - 1);   // the group's heading stays in view
        layout_.ensureVisible(first);
        for (int row = 0; row < count; ++row) {
            if (!layout_.visible(row)) continue;
            const Row &r = shown[size_t(row)];
            ui::ListItemSpec spec;
            if (r.heading != Heading::None) {   // a group's heading is a row of its own that the cursor skips
                spec.kind = ui::ListItemKind::Heading;
                spec.title = ui::Text::key(r.heading == Heading::Connected ? "settings.controllers.list.groupControllers"
                                           : r.heading == Heading::NotConnected ? "settings.controllers.list.groupNotConnected"
                                                                                  : "settings.controllers.list.groupSettings");
                ui::ListItemState none;
                ui::drawListItem(p, t, layout_.row(row), spec, none);
                continue;
            }
            const int i = r.item;
            switch (kindOf(i)) {
                case Kind::Controller:
                    spec.kind = ui::ListItemKind::Nav;      // A opens the input test
                    spec.title = ui::Text::data(rows[size_t(i)].name);
                    spec.disabled = !rows[size_t(i)].connected;
                    break;
                case Kind::ClearHistory:
                    spec.kind = ui::ListItemKind::Action;   // A asks before it forgets the controllers that are not connected
                    spec.title = ui::Text::key("settings.controllers.list.clearHistory");
                    break;
                case Kind::Unique:
                    spec.kind = ui::ListItemKind::Switch;   // A asks before it changes controller_unique_mapping
                    spec.title = ui::Text::key("settings.controllers.list.unique");
                    spec.checked = svc_.uniqueMappingOn();
                    break;
                case Kind::Bluetooth:
                    spec.kind = ui::ListItemKind::Action;   // A starts the Bluetooth search
                    spec.title = ui::Text::key(compactDisplay() ? "settings.controllers.list.bluetoothShort" : "settings.controllers.list.bluetooth");   // CRT: the long title is cut off
                    break;
            }
            ui::ListItemState st;
            st.cursor = i == flow_->cursor;
            ui::drawListItem(p, t, layout_.row(row), spec, st);
        }
        ui::drawScrollbar(p, t, list, count, layout_.visibleRows(), layout_.scroll());

        ui::drawSurface(p, t, detail, ui::SurfaceRole::Faint, t.px(ui::Radius::panel));
        const Rect inner = detail.inset(t.px(26));
        const int step = t.px(10);
        int y = inner.y;
        const int colW = std::min(inner.w, ui::readingWidth(t));   // left-aligned at the panel's inset, never centred
        auto line = [&](const std::string &text, bool bold, ui::TextTier tier) {
            y += ui::drawTextBlock(p, t, {inner.x, y, colW, std::max(0, inner.bottom() - y)}, text, ui::TextRole::Body, tier, bold) + step;
        };
        const Kind kind = kindOf(flow_->cursor);
        if (kind == Kind::ClearHistory) {
            line(tr("settings.controllers.clear.what"), false, ui::TextTier::Muted);
            line(tr("settings.controllers.clear.keeps"), false, ui::TextTier::Muted);
            return;
        }
        if (kind == Kind::Unique) {   // the per-port mapping switch: what it does, and what it costs
            const bool on = svc_.uniqueMappingOn();
            line(tr(on ? "settings.controllers.unique.stateOn" : "settings.controllers.unique.stateOff"), true, ui::TextTier::Primary);
            line(tr("settings.controllers.unique.what"), false, ui::TextTier::Muted);
            line(tr("settings.controllers.unique.cost"), false, ui::TextTier::Muted);
            return;
        }
        if (kind == Kind::Bluetooth) {
            line(tr("settings.controllers.list.bluetoothHelp"), false, ui::TextTier::Muted);
            return;
        }
        const ControllerInfo &d = rows[size_t(flow_->cursor)];
        line(d.name, true, ui::TextTier::Primary);
        const std::string ids = hex4(d.vendor) + ":" + hex4(d.product);
        line(d.connected ? ui::format("settings.controllers.detail.ids", {ids, tr(d.hasHat ? "settings.controllers.yes" : "settings.controllers.no")}) : ids,
             false, ui::TextTier::Faint);
        if (!d.connected) line(tr("settings.controllers.detail.notConnected"), false, ui::TextTier::Muted);
        if (!d.port.empty()) line(ui::format("settings.controllers.detail.port", {d.port}), false, ui::TextTier::Faint);
        if (d.connected && d.sharesMapping) {
            line(tr("settings.controllers.detail.shares"), false, ui::TextTier::Primary);   // Classic: the accent line
        }
        if (d.connected && d.uniqueMapping) {   // its mapping belongs to this connection: say which
            line(tr("settings.controllers.detail.perPort"), false, ui::TextTier::Primary);
        }
        // Every other controller with the same VID:PID, connected or remembered: what a mapping per model would share with it.
        std::vector<const ControllerInfo *> same;
        for (size_t j = 0; j < rows.size(); ++j)
            if (int(j) != flow_->cursor && rows[j].vendor == d.vendor && rows[j].product == d.product) same.push_back(&rows[j]);
        if (!same.empty()) {
            line(tr("settings.controllers.detail.sameIds"), false, ui::TextTier::Primary);
            const size_t shownCount = std::min<size_t>(same.size(), 3);
            for (size_t j = 0; j < shownCount; ++j)
                line(same[j]->port.empty() ? same[j]->name : ui::format("settings.controllers.detail.sameOne", {same[j]->name, same[j]->port}),
                     false, ui::TextTier::Faint);
            if (same.size() > shownCount) line(ui::format("settings.controllers.detail.sameMore", {std::to_string(same.size() - shownCount)}), false, ui::TextTier::Faint);
        }
        y += t.px(8);
        line(d.hasDeadzone ? ui::format("settings.controllers.detail.deadzoneSet", {std::to_string(d.deadzone)})
                           : tr("settings.controllers.detail.deadzoneNone"), false, ui::TextTier::Primary);
        line(tr(d.hasMapping ? "settings.controllers.detail.mappingSet" : "settings.controllers.detail.mappingNone"), false,
             ui::TextTier::Primary);
    }

    bool handle(Event event, PageStack &stack) override {
        clamp();
        const bool swallow = flow_->swallowStart;
        flow_->swallowStart = false;
        if (swallow && event == Event::Start) return true;   // the release of the Start that left the input test
        switch (event) {
            case Event::Up: if (flow_->cursor > 0) --flow_->cursor; break;
            case Event::Down: if (flow_->cursor + 1 < itemCount()) ++flow_->cursor; break;
            case Event::Left: flow_->cursor = std::max(0, flow_->cursor - layout_.pageStep()); break;   // a page: the visible rows
            case Event::Right: flow_->cursor = std::max(0, std::min(itemCount() - 1, flow_->cursor + layout_.pageStep())); break;
            case Event::Back: stack.pop(); break;      // onClose_(): back to Settings
            case Event::Confirm:
            case Event::Start:                          // Start acts like A (App::dispatch)
                switch (kindOf(flow_->cursor)) {
                    case Kind::ClearHistory: askClearHistory(stack); break;
                    case Kind::Unique: askUniqueMapping(stack); break;
                    case Kind::Bluetooth: openBluetoothFlow(svc_, flow_, stack); break;
                    case Kind::Controller:
                        if (const ControllerInfo *d = selected()) {
                            if (d->connected) stack.push(makeInputTestPage(svc_, flow_, *d));
                            else stack.toast(ui::Text::key("settings.controllers.notConnected"));
                        }
                        break;
                }
                break;
            case Event::X:                              // the left face button: the deadzone needs an analog stick
                if (const ControllerInfo *d = selected()) {
                    if (!d->connected) { stack.toast(ui::Text::key("settings.controllers.notConnected")); break; }
                    const PadSnapshot s = svc_.pad(d->deviceId);
                    if (s.connected && s.axes[code::kAbsX].present) stack.push(makeDeadzonePage(svc_, flow_, *d));
                    else stack.toast(ui::Text::key("settings.controllers.noStick"));
                }
                break;
            case Event::Y:                              // the top face button: button mapping
                if (const ControllerInfo *d = selected()) {
                    if (d->connected) openMappingFlow(svc_, flow_, *d, stack);
                    else stack.toast(ui::Text::key("settings.controllers.notConnected"));
                }
                break;
            default: break;
        }
        return true;
    }

    // Only what the focus really does: a connected controller (test, deadzone when it has a stick, set up buttons), the settings rows,
    // nothing for a controller that is not connected. Classic shows one static line for every focus.
    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        if (const ControllerInfo *d = selected()) {
            if (d->connected) {
                if (d->hasAnalogStick) h.push_back(ui::hint(ui::HintKey::X, "settings.controllers.hint.deadzone"));
                h.push_back(ui::hint(ui::HintKey::Y, "settings.controllers.hint.setup"));
                h.push_back(ui::hint(ui::HintKey::A, "settings.controllers.hint.test", true));
            }
        } else {
            switch (kindOf(flow_->cursor)) {
                case Kind::ClearHistory: h.push_back(ui::hint(ui::HintKey::A, "settings.controllers.hint.clear", true)); break;
                case Kind::Unique: h.push_back(ui::hint(ui::HintKey::A, "settings.controllers.hint.change", true)); break;
                case Kind::Bluetooth: h.push_back(ui::hint(ui::HintKey::A, "settings.controllers.hint.connect", true)); break;
                case Kind::Controller: break;
            }
        }
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    enum class Kind { Controller, ClearHistory, Unique, Bluetooth };
    enum class Heading { None, Connected, NotConnected, Settings };
    struct Row {
        Heading heading = Heading::None;
        int item = -1;   // the item (as the cursor counts) when it is not a heading
    };

    // The items, as the cursor counts them: the connected controllers, then the remembered ones, then the settings rows: "Clear
    // controller history" (only with a remembered controller), the per-port mapping switch and (with a Bluetooth adapter) the pairing row.
    int connectedCount() const {
        int n = 0;
        for (const ControllerInfo &c : svc_.controllers()) n += c.connected ? 1 : 0;
        return n;
    }
    int rememberedCount() const { return int(svc_.controllers().size()) - connectedCount(); }
    int itemCount() const { return int(svc_.controllers().size()) + (rememberedCount() > 0 ? 1 : 0) + 1 + (bluetooth_ ? 1 : 0); }
    Kind kindOf(int item) const {
        const int n = int(svc_.controllers().size());
        if (item < n) return Kind::Controller;
        int j = item - n;
        if (rememberedCount() > 0) {
            if (j == 0) return Kind::ClearHistory;
            --j;
        }
        return j == 0 ? Kind::Unique : Kind::Bluetooth;
    }
    // The list on screen has up to three headings ("Connected", "Not connected", "Settings") that the cursor skips: the cursor and every
    // other part of the page count the items without them. displayRows() is the list as drawn, displayRow() the row of an item.
    std::vector<Row> displayRows() const {
        std::vector<Row> out;
        const int connected = connectedCount();
        const int n = int(svc_.controllers().size());
        auto heading = [&out](Heading h) { Row r; r.heading = h; out.push_back(r); };
        auto item = [&out](int i) { Row r; r.item = i; out.push_back(r); };
        if (connected > 0) heading(Heading::Connected);
        for (int i = 0; i < connected; ++i) item(i);
        if (n > connected) heading(Heading::NotConnected);
        for (int i = connected; i < n; ++i) item(i);
        heading(Heading::Settings);
        for (int i = n; i < itemCount(); ++i) item(i);
        return out;
    }
    static int displayRow(const std::vector<Row> &rows, int item) {
        for (size_t r = 0; r < rows.size(); ++r)
            if (rows[r].heading == Heading::None && rows[r].item == item) return int(r);
        return 0;
    }
    // Forgets the controllers that are not connected. Mappings and MiSTer.ini stay as they are, so ask only briefly.
    void askClearHistory(PageStack &stack) {
        ConfirmSpec spec;
        spec.title = ui::Text::key("settings.controllers.clear.ask.title");
        spec.body = ui::Text::key("settings.controllers.clear.ask.body");
        spec.confirmHint = ui::Text::key("settings.controllers.clear.ask.confirm");
        ControllersService *svc = &svc_;
        std::shared_ptr<ListFlow> flow = flow_;
        spec.onConfirm = [svc, flow](PageStack &s) {
            if (svc->clearControllerHistory()) {
                flow->cursor = int(svc->controllers().size());   // the row that was below "Clear controller history": the per-port switch
                s.toast(ui::Text::key("settings.controllers.clear.done"));
            } else {
                pushError(s, "settings.controllers.clear.failed.title", "settings.controllers.clear.failed.body");
            }
        };
        stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(spec)));
    }
    // controller_unique_mapping changes every mapping file's name, so every controller has to be mapped again: ask first.
    void askUniqueMapping(PageStack &stack) {
        const bool turnOn = !svc_.uniqueMappingOn();
        ConfirmSpec spec;
        spec.title = ui::Text::key(turnOn ? "settings.controllers.unique.askOn.title" : "settings.controllers.unique.askOff.title");
        spec.body = ui::Text::key(turnOn ? "settings.controllers.unique.askOn.body" : "settings.controllers.unique.askOff.body");
        spec.confirmHint = ui::Text::key(turnOn ? "settings.controllers.unique.askOn.confirm" : "settings.controllers.unique.askOff.confirm");
        spec.icon = ui::IconId::Alert;   // a notice: the mappings start over
        ControllersService *svc = &svc_;
        spec.onConfirm = [svc, turnOn](PageStack &s) {
            if (svc->setUniqueMapping(turnOn)) s.toast(ui::Text::key(turnOn ? "settings.controllers.unique.savedOn" : "settings.controllers.unique.savedOff"));
            else pushError(s, "settings.controllers.unique.failed.title", "settings.controllers.unique.failed.body");
        };
        stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(spec)));
    }
    void clamp() { flow_->cursor = std::max(0, std::min(flow_->cursor, std::max(0, itemCount() - 1))); }
    const ControllerInfo *selected() const {
        const std::vector<ControllerInfo> &rows = svc_.controllers();
        return flow_->cursor >= 0 && flow_->cursor < int(rows.size()) ? &rows[size_t(flow_->cursor)] : nullptr;
    }

    ControllersService &svc_;
    std::shared_ptr<ListFlow> flow_;
    bool bluetooth_ = false;
    ui::ListLayout layout_;
};

// ------------------------------------------------------------------------------------------------ input test

// Classic: Mode::InputTest. Every input only lights up; the way out is Start held 5 s or 30 s without any input.
class InputTestPage : public SettingsPage {
public:
    InputTestPage(ControllersService &s, std::shared_ptr<ListFlow> flow, const ControllerInfo &d) : svc_(s), flow_(std::move(flow)), dev_(d) {
        pad_ = svc_.pad(dev_.deviceId);
        logic_.begin(pad_);
        history_.begin(pad_);
    }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float dt, PageStack &stack) override {
        const PadSnapshot now = svc_.pad(dev_.deviceId);
        const InputTestLogic::Outcome o = logic_.update(dt, now);
        if (o == InputTestLogic::Outcome::Disconnected) {   // a disconnect falls back to a fresh list
            svc_.refreshControllers();
            flow_->cursor = 0;
            stack.pop();
            return true;
        }
        if (o == InputTestLogic::Outcome::Exit) {
            flow_->swallowStart = now.keys[code::kBtnStart] || now.logicalKeys[code::kBtnStart];   // still held: its release comes next
            stack.pop();
            return true;
        }
        const long idleShown = logic_.idle() > 0.0f ? std::lround(InputTestLogic::kIdleSeconds - logic_.idle()) : -1;
        const bool holdShown = logic_.startHold() > 0.0f;
        if (konami_.update(now) && flow_->onKonami)
            stack.toast(ui::Text::key(flow_->onKonami() ? "settings.controllers.test.devOn" : "settings.controllers.test.devAlready"));
        const bool pressed = history_.update(dt, now);
        const bool changed = pressed || !sameSnapshot(now, pad_) || idleShown != idleShown_ || holdShown != holdShown_ ||
                             (holdShown && int(logic_.startHold() * 20) != holdStep_);
        pad_ = now;
        idleShown_ = idleShown;
        holdShown_ = holdShown;
        holdStep_ = int(logic_.startHold() * 20);
        return changed;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const Rect &content) override {
        // Whenever nothing is pressed the countdown is the header's info (words, not colour); it disappears with the next input.
        ui::Text info;
        if (logic_.idle() > 0.0f)
            info = ui::Text::data(ui::format("settings.controllers.test.idle", {whole(InputTestLogic::kIdleSeconds - logic_.idle())}));
        const Rect body = drawHeader(p, t, content, ui::format("settings.controllers.test.title", {dev_.name}), info);
        // The page's one instruction, centred over the pad (the pad is centred too: one axis).
        const int lineH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body)) + t.px(10);
        ui::drawLabel(p, t, {body.x, body.y, body.w, lineH}, tr("settings.controllers.test.instruction"), ui::TextRole::Body, ui::TextTier::Primary, ui::Align::Center);
        Rect pad{body.x, body.y + lineH, body.w, body.h - lineH};
        // Start held: the shared hold hint with its bar (HoldProgress), in a row of its own so the pad does not move.
        const int holdH = t.px(44);
        pad.h -= holdH;
        if (logic_.startHold() > 0.0f) {
            const int w = std::min(body.w, t.px(480));
            ui::drawHoldProgress(p, t, {body.x + (body.w - w) / 2, pad.bottom(), w, holdH}, ui::hint(ui::HintKey::Start, "settings.controllers.hint.exit", true, true),
                                 std::min(1.0f, logic_.startHold() / InputTestLogic::kHoldSeconds));
        }
        drawInputTestPad(p, t, pad, pad_);

        drawCodePanels(p, t, body, pad);
    }

    bool handle(Event, PageStack &) override { return true; }   // nothing acts: every press only lights up

    // Classic: "Press buttons or move sticks to test   Hold Start 5s to exit" (the first half is the page's instruction line).
    std::vector<ui::Hint> hints() const override {
        return {ui::hint(ui::HintKey::Start, "settings.controllers.hint.exit", true, true)};
    }

private:
    // Left of the pad: who the pad says it is and which button codes it reports. Right of it: every press with its code and the
    // seconds since the test opened, newest first. What a report about a pad whose buttons do the wrong thing needs, in a photo.
    void drawCodePanels(ui::Painter &p, const ui::Theme &t, const Rect &body, const Rect &pad) const {
        const int gap = t.px(40);
        const int groupWidth = t.px(170) * 3 + t.px(34) * 2;           // the width of the pad drawing (PadDiagram)
        const int side = std::max(0, (body.w - groupWidth) / 2 - gap);
        const int top = pad.y + t.px(24);
        const int height = std::max(0, pad.bottom() - top);
        if (side < t.px(240)) return;                                    // no room (a narrow area): the drawing alone

        // Left: label/value rows, the code ranges with the names of their first and last button.
        std::vector<ui::KeyValueEntry> rows;
        auto row = [&](const std::string &label, const std::string &value) {
            ui::KeyValueEntry e;
            e.label = ui::Text::data(label);
            e.value = ui::Text::data(value);
            rows.push_back(e);
        };
        auto heading = [&](const char *key) {
            ui::KeyValueEntry e;
            e.kind = ui::KeyValueKind::Heading;
            e.label = ui::Text::key(key);
            rows.push_back(e);
        };
        heading("settings.controllers.test.padHeading");
        if (compactDisplay()) {
            // The CRT displays: no room for the code list and the press history. The two IDs stand one under the other (label, then value), so
            // neither is cut off.
            const int used = ui::drawKeyValueList(p, t, {body.x, top, side, height}, rows);
            int y = top + used + t.px(6);
            const int small = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
            const int body1 = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));
            for (const auto &id : {std::make_pair("settings.controllers.test.vendor", hex4(dev_.vendor)),
                                   std::make_pair("settings.controllers.test.product", hex4(dev_.product))}) {
                ui::drawLabel(p, t, {body.x, y, side, small}, tr(id.first), ui::TextRole::Small, ui::TextTier::Muted);
                y += small + t.px(2);
                ui::drawLabel(p, t, {body.x, y, side, body1}, id.second, ui::TextRole::Body, ui::TextTier::Primary);
                y += body1 + t.px(8);
            }
            return;
        }
        row(tr("settings.controllers.test.vendor"), hex4(dev_.vendor));
        row(tr("settings.controllers.test.product"), hex4(dev_.product));
        ui::KeyValueEntry gapRow;
        gapRow.kind = ui::KeyValueKind::Spacer;
        rows.push_back(gapRow);
        heading("settings.controllers.test.reportedHeading");
        const std::vector<CodeRange> ranges = reportedRanges(pad_);
        if (ranges.empty()) row(tr("settings.controllers.test.reportedNone"), "");
        for (const CodeRange &r : ranges) {
            const std::string codes = r.first == r.last ? rawCodeHex(r.first) : rawCodeHex(r.first) + "-" + rawCodeHex(r.last);
            // Without the common "BTN_": the code column says which kind of key it is, and the value column stays short.
            auto shortName = [](uint16_t c) { std::string n = rawCodeName(c); return n.compare(0, 4, "BTN_") == 0 ? n.substr(4) : n; };
            const std::string names = r.first == r.last ? shortName(r.first) : shortName(r.first) + " \xE2\x80\x93 " + shortName(r.last);
            row(codes, names);
        }
        ui::drawKeyValueList(p, t, {body.x, top, side, height}, rows);

        // Right: the presses, newest first, as many as fit under the header.
        const Rect right{body.right() - side, top, side, height};
        const std::vector<PressHistory::Entry> &entries = history_.entries();
        if (entries.empty()) {
            ui::drawTextBlock(p, t, right, tr("settings.controllers.test.noPresses"), ui::TextRole::Body, ui::TextTier::Muted);
            return;
        }
        const std::vector<ui::TableColumn> columns = {{ui::Text::key("settings.controllers.test.colTime"), 24},
                                                      {ui::Text::key("settings.controllers.test.colButton"), 44},
                                                      {ui::Text::key("settings.controllers.test.colCode"), 32}};
        const int fit = std::max(1, (right.h - t.px(36)) / ui::tableRowHeight(t));
        std::vector<ui::TableRow> table;
        for (size_t i = 0; i < entries.size() && int(i) < fit; ++i) {
            char when[24];
            std::snprintf(when, sizeof(when), "%.1f s", double(entries[i].seconds));
            table.push_back({{when, false}, {rawCodeName(entries[i].code), false}, {rawCodeHex(entries[i].code), false}});
        }
        ui::drawTable(p, t, right, columns, table, -1);
    }

    ControllersService &svc_;
    std::shared_ptr<ListFlow> flow_;
    ControllerInfo dev_;
    InputTestLogic logic_;
    KonamiCode konami_;
    PressHistory history_;
    PadSnapshot pad_;
    long idleShown_ = -1;
    bool holdShown_ = false;
    int holdStep_ = 0;
};

// ------------------------------------------------------------------------------------------------ deadzone

// Classic: Mode::Deadzone (enterDeadzone, handleDeadzoneAction, renderDeadzone).
class DeadzonePage : public SettingsPage {
public:
    DeadzonePage(ControllersService &s, std::shared_ptr<ListFlow> flow, const ControllerInfo &d) : svc_(s), flow_(std::move(flow)), dev_(d) {
        int existing = 0;
        value_ = svc_.readDeadzone(dev_.deviceId, existing) ? existing : 25;   // read again from MiSTer.ini, else 25
        pad_ = svc_.pad(dev_.deviceId);
    }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &stack) override {
        const PadSnapshot now = svc_.pad(dev_.deviceId);
        if (!now.connected) {   // a disconnect falls back to a fresh list
            svc_.refreshControllers();
            flow_->cursor = 0;
            stack.pop();
            return true;
        }
        const bool changed = now.axes[code::kAbsX].value != pad_.axes[code::kAbsX].value || now.axes[code::kAbsX].present != pad_.axes[code::kAbsX].present;
        pad_ = now;
        return changed;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const Rect &content) override {
        const Rect area = drawHeader(p, t, content, ui::format("settings.controllers.deadzone.title", {dev_.name}));
        // One column, the reading width, left-aligned at the header's edge.
        const Rect body{area.x, area.y, std::min(area.w, ui::readingWidth(t)), area.h};
        const int headH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading)) + t.px(8);
        ui::drawLabel(p, t, {body.x, body.y, body.w, headH}, ui::format("settings.controllers.deadzone.value", {std::to_string(value_)}),
                      ui::TextRole::Heading, ui::TextTier::Primary, ui::Align::Left, true);
        const Rect track{body.x, body.y + headH + t.px(24), body.w, t.px(20)};
        p.fillRoundedRect(track, t.px(10), t.palette.surface.withAlpha(160));
        p.fillRoundedRect({track.x, track.y, int(long(track.w) * value_ / 100), track.h}, t.px(10), t.palette.accent);
        const AxisReading &x = pad_.axes[code::kAbsX];
        if (x.present && x.maximum > x.minimum) {   // the stick's position: a mark that is a shape, not a colour
            const float fraction = float(x.value - x.minimum) / float(x.maximum - x.minimum);
            const int dotX = track.x + int(float(track.w) * fraction);
            p.fillRoundedRect({dotX - t.px(6), track.y - t.px(14), t.px(12), t.px(48)}, t.px(4), t.palette.textPrimary);
        }
        int y = track.bottom() + t.px(34);
        y += ui::drawTextBlock(p, t, {body.x, y, body.w, std::max(0, area.bottom() - y)}, tr("settings.controllers.deadzone.help"), ui::TextRole::Body,
                               ui::TextTier::Muted) + t.px(16);
        char vid[16];
        std::snprintf(vid, sizeof(vid), "0x%04x%04x", unsigned(dev_.vendor) & 0xFFFFu, unsigned(dev_.product) & 0xFFFFu);
        ui::drawTextBlock(p, t, {body.x, y, body.w, std::max(0, area.bottom() - y)},
                          ui::format("settings.controllers.deadzone.writes", {vid, std::to_string(value_)}), ui::TextRole::Small, ui::TextTier::Faint);
    }

    bool handle(Event event, PageStack &stack) override {
        switch (event) {
            case Event::Left: value_ = std::max(0, value_ - 1); break;
            case Event::Right: value_ = std::min(100, value_ + 1); break;
            case Event::Back: stack.pop(); break;   // nothing saved, no message
            case Event::Confirm:
            case Event::Start:
                if (svc_.saveDeadzone(dev_.deviceId, value_)) {
                    stack.toast(ui::Text::key("settings.controllers.deadzone.saved"));
                    stack.pop();
                } else {
                    pushError(stack, "settings.controllers.saveFailed", "settings.controllers.deadzone.failed");   // stays here
                }
                break;
            default: break;
        }
        return true;
    }

    std::vector<ui::Hint> hints() const override {
        return {ui::hint(ui::HintKey::LeftRight, "settings.controllers.hint.changeDeadzone"), ui::hint(ui::HintKey::A, "settings.controllers.hint.save", true),
                ui::hint(ui::HintKey::B, "hint.cancel", true)};
    }

private:
    ControllersService &svc_;
    std::shared_ptr<ListFlow> flow_;
    ControllerInfo dev_;
    int value_ = 25;
    PadSnapshot pad_;
};

}  // namespace

// ------------------------------------------------------------------------------------------------ factories, texts

std::unique_ptr<SettingsPage> makeListPage(ControllersService &s, std::shared_ptr<ListFlow> flow) { return std::unique_ptr<SettingsPage>(new ListPage(s, std::move(flow))); }
std::unique_ptr<SettingsPage> makeInputTestPage(ControllersService &s, std::shared_ptr<ListFlow> f, const ControllerInfo &d) { return std::unique_ptr<SettingsPage>(new InputTestPage(s, std::move(f), d)); }
std::unique_ptr<SettingsPage> makeDeadzonePage(ControllersService &s, std::shared_ptr<ListFlow> f, const ControllerInfo &d) { return std::unique_ptr<SettingsPage>(new DeadzonePage(s, std::move(f), d)); }

// The exact Classic English texts (src/legacy/ControllersScreen.cpp). `{A}`, `{START}`, ... are button placeholders the framework
// prints in the user's layout (Classic ran these strings through formatButtonLabels).
void registerPageStrings(ui::Catalog &c) {
    // List
    c.set("settings.controllers.list.title", "Controllers");
    c.set("settings.controllers.list.empty", "No controller connected");
    c.set("settings.controllers.list.empty.why", "There is nothing to test or set up yet.");
    c.set("settings.controllers.list.empty.next", "Connect a controller, then open Controllers again.");
    c.set("settings.controllers.list.count1", "{1} controller");
    c.set("settings.controllers.list.count", "{1} controllers");
    c.set("settings.controllers.hint.connect", "Connect controller");
    c.set("settings.controllers.hint.change", "Change");
    c.set("settings.controllers.list.groupControllers", "Connected");
    c.set("settings.controllers.list.groupNotConnected", "Not connected");
    c.set("settings.controllers.list.clearHistory", "Clear controller history");
    c.set("settings.controllers.hint.clear", "Clear history");
    c.set("settings.controllers.clear.what", "Removes the controllers that are not connected from this list.");
    c.set("settings.controllers.clear.keeps", "Button mappings and deadzones stay as they are.");
    c.set("settings.controllers.clear.ask.title", "Clear controller history?");
    c.set("settings.controllers.clear.ask.body", "The controllers that are not connected disappear from the list. Their button mappings and deadzones are not touched, and a controller shows up again when you connect it.");
    c.set("settings.controllers.clear.ask.confirm", "Clear");
    c.set("settings.controllers.clear.done", "Controller history cleared");
    c.set("settings.controllers.clear.failed.title", "Could not clear the history");
    c.set("settings.controllers.clear.failed.body", "Nothing was changed.");
    c.set("settings.controllers.notConnected", "This controller is not connected");
    c.set("settings.controllers.detail.notConnected", "Not connected");
    c.set("settings.controllers.detail.sameIds", "Same VID:PID as");
    c.set("settings.controllers.detail.sameOne", "{1}  \xC2\xB7  {2}");
    c.set("settings.controllers.detail.sameMore", "+{1} more");
    c.set("settings.controllers.list.groupSettings", "Settings");
    c.set("settings.controllers.list.unique", "Mapping per port");
    c.set("settings.controllers.unique.stateOn", "On: one mapping per USB port.");
    c.set("settings.controllers.unique.stateOff", "Off: one mapping per model.");
    c.set("settings.controllers.unique.what", "For two identical controllers with different buttons. Each stays in its port.");
    c.set("settings.controllers.unique.cost", "Changing it resets all mappings.");
    c.set("settings.controllers.unique.askOn.title", "Mapping per port?");
    c.set("settings.controllers.unique.askOn.body", "It is necessary to remap all of your controllers. Also remember to plug in controllers into the same physical USB port again.");
    c.set("settings.controllers.unique.askOn.confirm", "Turn on");
    c.set("settings.controllers.unique.askOff.title", "One mapping per model?");
    c.set("settings.controllers.unique.askOff.body", "Controllers of the same model share one mapping again. The mappings you made per port no longer apply.");
    c.set("settings.controllers.unique.askOff.confirm", "Turn off");
    c.set("settings.controllers.unique.savedOn", "Separate mapping for each port is on");
    c.set("settings.controllers.unique.savedOff", "One mapping per model again");
    c.set("settings.controllers.unique.failed.title", "Could not change the setting");
    c.set("settings.controllers.unique.failed.body", "Nothing was changed. MiSTer.ini could not be saved.");
    c.set("settings.controllers.detail.perPort", "Its mapping belongs to this port");
    c.set("settings.controllers.detail.port", "Port: {1}");
    c.set("settings.controllers.list.bluetooth", "Connect new controller via Bluetooth");
    c.set("settings.controllers.list.bluetoothShort", "Pair via BT");
    c.set("settings.controllers.list.bluetoothHelp", "Pair a new controller over Bluetooth. Put it into pairing mode first.");
    c.set("settings.controllers.detail.ids", "{1}  \xC2\xB7  hat: {2}");
    c.set("settings.controllers.yes", "yes");
    c.set("settings.controllers.no", "no");
    c.set("settings.controllers.detail.shares", "Shares its mapping with another identical controller below");
    c.set("settings.controllers.detail.deadzoneSet", "Deadzone: {1} (set)");
    c.set("settings.controllers.detail.deadzoneNone", "Deadzone: not set");
    c.set("settings.controllers.detail.mappingSet", "Button mapping: set");
    c.set("settings.controllers.detail.mappingNone", "Button mapping: not set");
    c.set("settings.controllers.noStick", "This controller has no analog stick to adjust");
    c.set("settings.controllers.hint.test", "Test controller");
    c.set("settings.controllers.hint.deadzone", "Stick deadzone");
    c.set("settings.controllers.hint.setup", "Set up buttons");
    // Input test
    c.set("settings.controllers.test.title", "Input test \xE2\x80\x94 {1}");
    c.set("settings.controllers.test.idle", "No input \xE2\x80\x94 leaving in {1}s");
    c.set("settings.controllers.test.devOn", "Developer mode on");
    c.set("settings.controllers.test.devAlready", "Developer mode is already on");
    c.set("settings.controllers.test.instruction", "Press buttons or move sticks to test");
    c.set("settings.controllers.hint.exit", "to go back");   // "Hold Start to go back": reads as a sentence
    c.set("settings.controllers.test.stick1", "Analog left");
    c.set("settings.controllers.test.stick2", "Analog right");
    c.set("settings.controllers.pad.analogLeftShort", "Left stick");   // CRT: the long caption is cut off
    c.set("settings.controllers.pad.analogRightShort", "Right stick");
    c.set("settings.controllers.pad.analogLeft", "Analog left");
    c.set("settings.controllers.pad.analogRight", "Analog right");
    c.set("settings.controllers.test.padHeading", "This controller");
    c.set("settings.controllers.test.vendor", "Vendor ID");
    c.set("settings.controllers.test.product", "Product ID");
    c.set("settings.controllers.test.reportedHeading", "Buttons it reports");
    c.set("settings.controllers.test.reportedNone", "None");
    c.set("settings.controllers.test.noPresses", "Every button you press is listed here with its code.");
    c.set("settings.controllers.test.colTime", "Time");
    c.set("settings.controllers.test.colButton", "Button");
    c.set("settings.controllers.test.colCode", "Code");
    c.set("settings.controllers.test.raw", "X {1} ({2} to {3})   Y {4} ({5} to {6})");
    // Pad parts (the wizard diagram and the test)
    c.set("settings.controllers.pad.l", "L");
    c.set("settings.controllers.pad.r", "R");
    c.set("settings.controllers.pad.l2", "L2");
    c.set("settings.controllers.pad.r2", "R2");
    c.set("settings.controllers.pad.home", "Home");
    c.set("settings.controllers.pad.up", "Up");
    c.set("settings.controllers.pad.down", "Down");
    c.set("settings.controllers.pad.left", "Left");
    c.set("settings.controllers.pad.right", "Right");
    // Deadzone
    c.set("settings.controllers.deadzone.title", "Deadzone \xE2\x80\x94 {1}");
    c.set("settings.controllers.deadzone.help", "Move the stick to see its position. It must move past this mark before MiSTer registers a direction.");
    c.set("settings.controllers.deadzone.value", "Deadzone: {1} of 100");
    c.set("settings.controllers.deadzone.writes", "Saved to MiSTer.ini as deadzone={1}, {2}");
    c.set("settings.controllers.hint.changeDeadzone", "Change deadzone");
    c.set("settings.controllers.hint.save", "Save");
    c.set("settings.controllers.deadzone.saved", "Stick deadzone saved");
    c.set("settings.controllers.saveFailed", "Could not save");
    c.set("settings.controllers.deadzone.failed", "MiSTer.ini could not be backed up or written. Nothing was changed.");
    c.set("settings.controllers.mapping.failed", "The mapping file could not be written.");
    c.set("settings.controllers.wizard.fallbackName", "Controller");
    c.set("settings.controllers.step.start", "{START}");
    c.set("settings.controllers.step.dpadRight", "D-pad Right");
    c.set("settings.controllers.step.dpadLeft", "D-pad Left");
    c.set("settings.controllers.step.dpadDown", "D-pad Down");
    c.set("settings.controllers.step.dpadUp", "D-pad Up");
    c.set("settings.controllers.step.faceBottom", "{A} (bottom)");
    c.set("settings.controllers.step.faceRight", "{B} (right)");
    c.set("settings.controllers.step.faceLeft", "{X} (left)");
    c.set("settings.controllers.step.faceTop", "{Y} (top)");
    c.set("settings.controllers.step.l", "L");
    c.set("settings.controllers.step.r", "R");
    c.set("settings.controllers.step.l2", "L2 (left trigger)");
    c.set("settings.controllers.step.r2", "R2 (right trigger)");
    c.set("settings.controllers.step.select", "{SELECT}");
    c.set("settings.controllers.step.stick1x", "Analog left: move it left and right");
    c.set("settings.controllers.step.stick1y", "Analog left: move it up and down");
    c.set("settings.controllers.step.stick2x", "Analog right: move it left and right");
    c.set("settings.controllers.step.stick2y", "Analog right: move it up and down");
    c.set("settings.controllers.step.l3", "Analog left: press it in (L3)");
    c.set("settings.controllers.step.r3", "Analog right: press it in (R3)");
    c.set("settings.controllers.step.menu", "Open the menu from inside a running game");
    c.set("settings.controllers.step.menuOk", "Confirm inside the menu (\"OK\")");
    c.set("settings.controllers.step.menuBack", "Cancel inside the menu (\"Back\")");
    c.set("settings.controllers.step.menuShort", "Menu: open");   // CRT
    c.set("settings.controllers.step.menuOkShort", "Menu: OK");
    c.set("settings.controllers.step.menuBackShort", "Menu: Back");
    registerFlowStrings(c);
}

}  // namespace controllers
}  // namespace patsgui
