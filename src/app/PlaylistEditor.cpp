#include "app/PlaylistEditor.h"

#include <algorithm>

#include "app/PlaylistIcons.h"
#include "app/TextEntryInput.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

void strings(ui::Catalog &c) {
    c.set("playlist.editor.name", "Playlist name");
    c.set("playlist.editor.icon", "Icon");
    c.set("playlist.problem.empty", "Give the playlist a name.");
    c.set("playlist.problem.exists", "A playlist with this name already exists. Choose another name.");
    c.set("playlist.problem.reserved", "That name is already used by a built-in list. Choose another name.");
    c.set("playlist.problem.toolong", "Use at most {1} characters.");
    c.set("playlist.problem.write", "Nothing was changed: the playlist could not be saved.");
    c.set("hint.editName", "Edit name");
    c.set("hint.chooseIcon", "Choose icon");
}

const char *problemKey(PlaylistResult r) {
    switch (r) {
        case PlaylistResult::Exists: return "playlist.problem.exists";
        case PlaylistResult::Reserved: return "playlist.problem.reserved";
        case PlaylistResult::TooLong: return "playlist.problem.toolong";
        default: return "playlist.problem.empty";
    }
}

}  // namespace

void registerPlaylistEditorStrings(ui::Catalog &c) { strings(c); }

std::vector<PlaylistEditor::Zone> PlaylistEditor::zones() const {
    std::vector<Zone> z;
    if (spec_.askName) z.push_back(Zone::Name);
    if (spec_.askIcon) z.push_back(Zone::Icon);
    z.push_back(Zone::Button);
    return z;
}

void PlaylistEditor::open(const Spec &spec) {
    spec_ = spec;
    open_ = true;
    typing_ = false;
    name_ = spec.name;
    icon_ = spec.icon.empty() ? std::string(kDefaultPlaylistIcon) : spec.icon;
    iconCursor_ = std::max(0, playlistIconIndex(icon_));
    iconScroll_ = 0;
    showIconCursor();
    recheck();
    zone_ = spec.askName ? Zone::Name : (spec.askIcon ? Zone::Icon : Zone::Button);
}

// Keeps the cursor's row inside the six visible rows (the grid has 15 rows and scrolls).
void PlaylistEditor::showIconCursor() {
    const int row = iconCursor_ / kPlaylistIconColumns;
    if (row < iconScroll_) iconScroll_ = row;
    if (row >= iconScroll_ + kPlaylistIconVisibleRows) iconScroll_ = row - kPlaylistIconVisibleRows + 1;
    const int lastScroll = kPlaylistIconCount / kPlaylistIconColumns - kPlaylistIconVisibleRows;
    iconScroll_ = std::max(0, std::min(iconScroll_, lastScroll));
}

void PlaylistEditor::close() {
    open_ = false;
    typing_ = false;
}

void PlaylistEditor::recheck() {
    if (!spec_.askName) { problem_ = PlaylistResult::Ok; return; }
    problem_ = library_.checkPlaylistName(name_, clean_, spec_.ignoreList);
}

void PlaylistEditor::openKeyboard() {
    ui::TextEntrySpec te;
    te.title = ui::Text::key("playlist.editor.name");
    te.placeholder = ui::Text::key("playlist.editor.name");
    te.value = name_;
    te.live = false;
    te.maxLength = kPlaylistNameMax;
    te.trim = true;
    te.doneHint = ui::Text::key("hint.done");
    entry_ = ui::TextEntryDialog(te);
    typing_ = true;
}

void PlaylistEditor::move(Event event) {
    const std::vector<Zone> z = zones();
    const size_t at = size_t(std::find(z.begin(), z.end(), zone_) - z.begin());
    if (zone_ == Zone::Icon) {
        const int cols = kPlaylistIconColumns;
        if (event == Event::Left && iconCursor_ % cols > 0) { --iconCursor_; return; }
        if (event == Event::Right && iconCursor_ % cols < cols - 1) { ++iconCursor_; return; }
        if (event == Event::Up && iconCursor_ >= cols) { iconCursor_ -= cols; showIconCursor(); return; }
        if (event == Event::Down && iconCursor_ + cols < kPlaylistIconCount) { iconCursor_ += cols; showIconCursor(); return; }
    }
    if (event == Event::Up && at > 0) zone_ = z[at - 1];
    else if (event == Event::Down && at + 1 < z.size()) zone_ = z[at + 1];
}

PlaylistEditor::Out PlaylistEditor::handle(Event event) {
    if (!open_) return Out::None;
    if (typing_) {
        char typed;
        if (isTextEvent(event, typed)) { entry_.type(typed); return Out::None; }
        ui::TextEntryEvent te;
        if (!mapTextEntryEvent(event, te)) return Out::None;   // the keyboard locks the screen behind it
        const ui::TextEntryResult r = entry_.handle(te);
        if (r == ui::TextEntryResult::Submitted) {
            typing_ = false;
            name_ = entry_.value();
            recheck();
            if (nameOk()) zone_ = spec_.askIcon ? Zone::Icon : Zone::Button;   // on to the next step
        } else if (r == ui::TextEntryResult::Cancelled) {
            typing_ = false;
        }
        return Out::None;
    }
    switch (event) {
        case Event::Up: case Event::Down: case Event::Left: case Event::Right:
            move(event);
            return Out::None;
        case Event::Confirm:
            if (zone_ == Zone::Name) openKeyboard();
            else if (zone_ == Zone::Icon) icon_ = playlistIcons()[iconCursor_];
            else if (nameOk()) return Out::Done;
            return Out::None;
        case Event::Start:   // Start confirms from anywhere: the icon chosen with A stays (the cursor only points), and the dialog is done when the name is valid
            if (zone_ == Zone::Name) { openKeyboard(); return Out::None; }
            return nameOk() ? Out::Done : Out::None;
        case Event::Back:
            close();
            return Out::Cancelled;
        default:
            return Out::None;   // a dialog swallows every other event
    }
}

std::vector<ui::Hint> PlaylistEditor::hints() const {
    if (typing_) return entry_.hints();
    std::vector<ui::Hint> h;
    h.push_back(ui::hint(zone_ == Zone::Icon ? ui::HintKey::Dpad : ui::HintKey::UpDown, "hint.move"));
    if (zone_ == Zone::Name) h.push_back(ui::hint(ui::HintKey::A, "hint.editName", true));
    else if (zone_ == Zone::Icon) h.push_back(ui::hint(ui::HintKey::A, "hint.chooseIcon", true));
    else if (nameOk()) h.push_back(ui::hint(ui::HintKey::A, spec_.button, true));
    if (zone_ == Zone::Icon && nameOk()) h.push_back(ui::hint(ui::HintKey::Start, spec_.button, true));   // Start: finish with the chosen icon
    h.push_back(ui::hint(ui::HintKey::B, "hint.cancel", true));
    return h;
}

void PlaylistEditor::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) const {
    if (!open_) return;
    p.fillRect(canvas, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});

    const int pad = t.px(ui::Space::pad);
    const int titleH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
    const int fieldH = t.px(64), noteH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small)) + t.px(8);
    const int buttonH = t.px(64), gap = t.px(18);
    const int labelH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small)) + t.px(6);
    // The icon cells are as large as the screen allows (up to 100), so the icons are easy to see from the couch.
    const int rows = kPlaylistIconVisibleRows;
    int fixed = 2 * pad + titleH + t.px(ui::Space::titleGap) + buttonH + t.px(48);
    if (spec_.askName) fixed += fieldH + noteH + gap;
    fixed += labelH + gap;
    const int cell = spec_.askIcon ? std::max(t.px(72), std::min(t.px(100), (canvas.h - fixed) / rows)) : t.px(84);
    const int gridW = cell * kPlaylistIconColumns, gridH = cell * rows;

    int h = 2 * pad + titleH + t.px(ui::Space::titleGap);
    if (spec_.askName) h += fieldH + noteH + gap;
    if (spec_.askIcon) h += labelH + gridH + gap;
    h += buttonH;
    const int w = std::max(gridW + 2 * pad, t.px(760));
    const ui::Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + std::max(0, (canvas.h - h) / 2), w, h};
    p.fillRoundedRect(panel, t.px(ui::Radius::panel), t.palette.surfaceHi);

    drawLabel(p, t, {panel.x + pad, panel.y + pad, panel.w - 2 * pad, titleH}, spec_.title.str(), ui::TextRole::Heading,
              ui::TextTier::Primary, ui::Align::Left, true);
    int y = panel.y + pad + titleH + t.px(ui::Space::titleGap);
    const int innerX = panel.x + pad, innerW = panel.w - 2 * pad;

    if (spec_.askName) {
        ui::TextFieldSpec f;
        f.placeholder = ui::Text::key("playlist.editor.name");
        f.value = name_;
        f.focused = zone_ == Zone::Name && !typing_;
        drawTextField(p, t, {innerX, y, innerW, fieldH}, f);
        y += fieldH;
        // The line under the name says why the button is not ready: plain words, never a code.
        if (problem_ != PlaylistResult::Ok) {
            std::string text = ui::Text::key(problemKey(problem_)).str();
            if (problem_ == PlaylistResult::TooLong) text = ui::format("playlist.problem.toolong", {std::to_string(kPlaylistNameMax)});
            drawLabelColor(p, t, {innerX, y + t.px(4), innerW, noteH}, text, ui::TextRole::Small,
                           name_.empty() ? t.palette.textMuted : t.tone(ui::Tone::Warning));
        }
        y += noteH + gap;
    }
    if (spec_.askIcon) {
        drawLabel(p, t, {innerX, y, innerW, labelH}, ui::Text::key("playlist.editor.icon").str(), ui::TextRole::Small, ui::TextTier::Muted);
        y += labelH;
        const int gx = panel.x + (panel.w - gridW) / 2;
        const int side = cell * 56 / 100;
        const int first = iconScroll_ * kPlaylistIconColumns;
        const int last = std::min(kPlaylistIconCount, first + rows * kPlaylistIconColumns);
        for (int i = first; i < last; ++i) {
            const ui::Rect box{gx + (i % kPlaylistIconColumns) * cell, y + ((i - first) / kPlaylistIconColumns) * cell, cell, cell};
            const ui::Rect tile = box.inset(t.px(5));
            const bool chosen = icon_ == playlistIcons()[i];
            const bool cursor = zone_ == Zone::Icon && !typing_ && i == iconCursor_;
            p.fillRoundedRect(tile, t.px(ui::Radius::row), chosen ? t.palette.surface : t.palette.backgroundLo);
            ui::BootstrapIcon icon(playlistIcons()[i], side, side);
            icon.drawIn(p, tile, cursor || chosen ? t.palette.focus : t.palette.textMuted);
            if (chosen) {   // the choice is ring + check, not color alone
                p.strokeRoundedRect(tile, t.px(ui::Radius::row), std::max(1, t.px(ui::Stroke::focus)), t.palette.accentText);
                const int c = t.px(20);
                ui::BootstrapIcon check("check-lg", c, c);
                check.draw(p, tile.right() - c - t.px(3), tile.y + t.px(3), t.palette.accentText);
            }
            if (cursor) drawFocusFrame(p, t, tile, t.px(ui::Radius::row));
        }
        ui::drawScrollbar(p, t, {gx, y, gridW + t.px(14), gridH}, kPlaylistIconCount / kPlaylistIconColumns, rows, iconScroll_);   // rows, not icons
        y += gridH + gap;
    }
    ui::ActionButtonExtra extra;
    extra.icon = spec_.buttonIcon;   // [+] Create (A): the icon says what the button does, the key at its right end how
    drawActionButton(p, t, {innerX, y, innerW, buttonH}, spec_.button.str(),
                     nameOk() ? ui::ButtonState::Ready : ui::ButtonState::Unavailable, zone_ == Zone::Button && !typing_, extra);

    if (typing_) entry_.draw(p, t, canvas);
}

}  // namespace patsgui
