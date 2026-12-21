#include "app/BoxartPicker.h"

#include <algorithm>

#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

void BoxartPicker::registerStrings(ui::Catalog &c) {
    c.set("boxart.title", "Choose box art");
    c.set("boxart.asking", "Searching {1}");
    c.set("boxart.saving", "Saving the box art");
    c.set("boxart.none", "No box art found for this game");
    c.set("boxart.sourceNone", "{1}: no cover found");
    c.set("boxart.hint.retry", "Try again");
    c.set("boxart.noSource", "No source is set up for box art");
    c.set("boxart.failed", "The box art could not be saved");
    c.set("boxart.hint.choose", "Use this box art");
    c.set("boxart.hint.back", "Back");
    c.set("boxart.hint.move", "Move");
}

void BoxartPicker::open(const GameRef &game) {
    game_ = game;
    open_ = true;
    stage_ = Stage::Searching;
    search_ = BoxartSearch();
    cursor_ = scroll_ = 0;
    seenCount_ = 0;
    clock_ = redrawIn_ = 0;
    title_ = library_.detail(game).info.title;
    library_.startBoxartSearch(game);
}

void BoxartPicker::close() {
    if (open_ && stage_ != Stage::Saving) library_.endBoxartSearch();
    open_ = false;
}

bool BoxartPicker::update(float dt) {
    if (!open_) return false;
    bool changed = false;
    clock_ += dt;
    if (stage_ == Stage::Saving) {
        const BoxartSave saved = library_.boxartSave();
        if (saved == BoxartSave::Done) { open_ = false; return true; }   // the library shows the new cover (its revision changed)
        if (saved == BoxartSave::Failed) {
            stage_ = Stage::Choosing;
            search_.error = ui::Text::key("boxart.failed").str();
            changed = true;
        }
    } else {
        const BoxartSearch now = library_.boxartSearch();
        if (now.candidates.size() != seenCount_ || now.phase != search_.phase) changed = true;
        seenCount_ = now.candidates.size();
        search_ = now;
        stage_ = now.phase == BoxartSearch::Phase::Searching && now.candidates.empty() ? Stage::Searching : Stage::Choosing;
        cursor_ = std::max(0, std::min(cursor_, std::max(0, int(search_.candidates.size()) - 1)));
    }
    // The spinner turns, and covers still on their way are picked up: a redraw about every 80 ms while one of them is on screen.
    const bool busy = stage_ == Stage::Saving || stage_ == Stage::Searching || search_.phase == BoxartSearch::Phase::Searching || pendingImages_;
    redrawIn_ -= dt;
    if (busy && redrawIn_ <= 0) { redrawIn_ = 0.08f; changed = true; }
    return changed;
}

bool BoxartPicker::handle(Event event) {
    if (!open_) return false;
    if (event == Event::Back) { close(); return true; }
    if (stage_ != Stage::Choosing) return true;
    const int count = int(search_.candidates.size());
    if (count == 0) {
        if (event == Event::Confirm && search_.phase != BoxartSearch::Phase::Searching) open(game_);   // "Try again"
        return true;
    }
    const int cols = std::max(1, columns_);
    switch (event) {
        case Event::Left:  if (cursor_ > 0) --cursor_; break;
        case Event::Right: if (cursor_ + 1 < count) ++cursor_; break;
        case Event::Up:    if (cursor_ - cols >= 0) cursor_ -= cols; break;
        case Event::Down:  if (cursor_ + cols < count) cursor_ += cols; else if (cursor_ / cols < (count - 1) / cols) cursor_ = count - 1; break;
        case Event::Confirm:
            library_.chooseBoxart(game_, search_.candidates[size_t(cursor_)].id);
            stage_ = Stage::Saving;
            search_.error.clear();
            clock_ = 0;
            break;
        default: break;
    }
    return true;
}

std::vector<ui::Hint> BoxartPicker::hints() const {
    std::vector<ui::Hint> o;
    if (stage_ == Stage::Choosing && !search_.candidates.empty()) {
        o.push_back(ui::hint(ui::HintKey::UpDown, "boxart.hint.move"));
        o.push_back(ui::hint(ui::HintKey::A, "boxart.hint.choose", true));
    } else if (stage_ == Stage::Choosing && search_.phase != BoxartSearch::Phase::Searching) {
        o.push_back(ui::hint(ui::HintKey::A, "boxart.hint.retry", true));   // nothing found: ask again
    }
    o.push_back(ui::hint(ui::HintKey::B, "boxart.hint.back", true));
    return o;
}

void BoxartPicker::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    using namespace ui;
    const int headH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    const int bodyH = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    drawLabel(p, t, {area.x, area.y, area.w, headH}, Text::key("boxart.title").str(), TextRole::Heading, TextTier::Primary, Align::Left, true);
    int y = area.y + headH + t.px(Space::titleGap);

    // The game, so it is clear which cover is being chosen.
    if (!title_.empty()) {
        drawLabel(p, t, {area.x, y, area.w, bodyH}, title_, TextRole::Body, TextTier::Primary, Align::Left, true);
        y += bodyH + t.px(6);
    }

    // One status line: a spinner and what is happening while it lasts; nothing once the covers are there.
    const bool waiting = stage_ == Stage::Searching || stage_ == Stage::Saving || search_.phase == BoxartSearch::Phase::Searching;
    if (waiting) {
        std::string status;
        if (stage_ == Stage::Saving) status = Text::key("boxart.saving").str();
        else if (!search_.sources.empty()) {
            std::string names;
            for (size_t i = 0; i < search_.sources.size(); ++i)
                names += (i == 0 ? "" : (i + 1 == search_.sources.size() ? " and " : ", ")) + search_.sources[i].name;
            status = format("boxart.asking", {names});
        }
        const int spin = std::max(t.px(24), bodyH);
        drawSpinner(p, {area.x, y, spin, spin}, t.palette.textPrimary, clock_);
        drawLabel(p, t, {area.x + spin + t.px(12), y + (spin - bodyH) / 2, area.w - spin - t.px(12), bodyH}, status, TextRole::Body, TextTier::Muted);
        y += spin + t.px(14);
    } else {
        y += t.px(8);
    }
    const Rect grid{area.x, y, area.w, std::max(0, area.bottom() - y)};

    pendingImages_ = false;
    if (stage_ == Stage::Saving) return;
    // What each source had to say: after a search that found nothing, one line per source (the reason a source failed is in warning tone);
    // under the covers, only the ones that went wrong.
    const int rowH = bodyH + t.px(10);
    auto sourceLine = [&](const BoxartSourceResult &s, int lineY) {
        if (!s.problem.empty()) drawStatus(p, t, grid.x, lineY, Tone::Warning, s.problem, TextRole::Body);
        else drawStatus(p, t, grid.x, lineY, Tone::Neutral, format("boxart.sourceNone", {s.name}), TextRole::Body);
    };
    if (search_.candidates.empty()) {
        if (stage_ == Stage::Choosing || search_.phase == BoxartSearch::Phase::Failed) {
            int ly = grid.y;
            drawLabel(p, t, {grid.x, ly, grid.w, bodyH}, search_.sources.empty() ? Text::key("boxart.noSource").str() : Text::key("boxart.none").str(),
                      TextRole::Body, TextTier::Primary, Align::Left, true);
            ly += rowH + t.px(6);
            for (const BoxartSourceResult &s : search_.sources) { sourceLine(s, ly); ly += rowH; }
            if (!search_.error.empty()) drawStatus(p, t, grid.x, ly, Tone::Warning, search_.error, TextRole::Body);
        }
        return;
    }
    int problems = 0;
    for (const BoxartSourceResult &s : search_.sources) if (s.done && !s.problem.empty()) ++problems;
    Rect coverArea = grid;
    coverArea.h = std::max(0, grid.h - problems * rowH);
    if (problems > 0 && !waiting) {
        int ly = grid.bottom() - problems * rowH;
        for (const BoxartSourceResult &s : search_.sources) if (s.done && !s.problem.empty()) { sourceLine(s, ly); ly += rowH; }
    }

    // The covers: cells of a fixed size, as many columns as fit, scrolled by whole rows so the focused one is always in view. Under each cover its
    // source (bold) and, below, what tells it apart; both in the body size and cut at the cell's edge.
    const int gap = t.px(20);
    const int imgW = t.compact() ? t.px(200) : t.px(260), imgH = imgW;
    const TextRole captionRole = t.compact() ? TextRole::Small : TextRole::Body;   // CRT: "TheGamesDB" has to fit a narrow cell
    const int lineH = p.lineHeight(FontRole::Regular, t.size(captionRole));
    const int captionH = lineH * 2 + t.px(8);
    const int cellW = imgW, cellH = imgH + captionH;
    columns_ = std::max(1, (coverArea.w + gap) / (cellW + gap));
    visibleRows_ = std::max(1, (coverArea.h + gap) / (cellH + gap));
    const int rows = (int(search_.candidates.size()) + columns_ - 1) / columns_;
    const int focusRow = cursor_ / columns_;
    if (focusRow < scroll_) scroll_ = focusRow;
    if (focusRow >= scroll_ + visibleRows_) scroll_ = focusRow - visibleRows_ + 1;
    scroll_ = std::max(0, std::min(scroll_, std::max(0, rows - visibleRows_)));
    const int shownColumns = std::min(columns_, int(search_.candidates.size()));
    const int usedW = shownColumns * cellW + (shownColumns - 1) * gap;
    (void)usedW;
    const int x0 = grid.x;   // from the left, so the covers already there do not move when more arrive
    p.pushClip(coverArea.inset(-t.px(8)));
    for (int row = scroll_; row < std::min(rows, scroll_ + visibleRows_); ++row) {
        for (int col = 0; col < columns_; ++col) {
            const int index = row * columns_ + col;
            if (index >= int(search_.candidates.size())) break;
            const BoxartCandidate &c = search_.candidates[size_t(index)];
            const Rect cell{x0 + col * (cellW + gap), grid.y + (row - scroll_) * (cellH + gap), cellW, cellH};
            const Rect pic{cell.x, cell.y, imgW, imgH};
            drawSurface(p, t, pic, SurfaceRole::Faint, t.px(Radius::chip));
            const Art art = library_.boxartCandidateArt(c.id);
            if (art.loading) pendingImages_ = true;
            if (art.image && art.image->valid()) p.drawImage(*art.image, pic.inset(t.px(8)).fitAspect(art.image->width(), art.image->height()), 255, t.px(Radius::chip));
            if (index == cursor_) drawFocusFrame(p, t, pic.inset(-t.px(5)), t.px(Radius::chip) + t.px(5));
            const int textY = pic.bottom() + t.px(8);
            drawLabel(p, t, {cell.x, textY, cellW, lineH}, c.source, captionRole, TextTier::Primary, Align::Center, true);
            if (!c.note.empty()) drawLabel(p, t, {cell.x, textY + lineH, cellW, lineH}, c.note, captionRole, TextTier::Muted, Align::Center);
        }
    }
    p.popClip();
}

}  // namespace patsgui
