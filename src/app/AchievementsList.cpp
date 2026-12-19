#include "app/AchievementsList.h"

#include <algorithm>

#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

void AchievementsList::registerStrings(ui::Catalog &c) {
    c.set("achievements.title", "Achievements");
    c.set("achievements.summary", "{1} of {2} achieved  \xC2\xB7  {3} of {4} points");
    c.set("achievements.achieved", "Achieved ({1})");
    c.set("achievements.notAchieved", "Not achieved ({1})");
    c.set("achievements.noneAchieved", "Nothing yet. Your first one shows up here.");
    c.set("achievements.allAchieved", "All achieved.");
    c.set("achievements.pts", "{1} pts");
    c.set("achievements.pt", "{1} pt");
}

void AchievementsList::open(const RaGameProgress &progress, bool feed) {
    progress_ = progress;
    feed_ = feed;
    open_ = true;
    cursor_ = 0;
    scroll_ = 0;
    rebuild();
}

void AchievementsList::rebuild() {
    rows_.clear();
    auto heading = [&](const char *key, size_t count) {
        Row r;
        r.kind = Row::Kind::Heading;
        r.text = ui::Text::data(ui::format(key, {std::to_string(count)}));
        rows_.push_back(r);
    };
    auto note = [&](const char *key) {
        Row r;
        r.kind = Row::Kind::Note;
        r.text = ui::Text::key(key);
        rows_.push_back(r);
    };
    if (!feed_) {
        heading("achievements.achieved", progress_.achieved.size());
        if (progress_.achieved.empty()) note("achievements.noneAchieved");
    }
    for (const RaGameAchievement &a : progress_.achieved) { Row r; r.item = &a; r.achieved = true; rows_.push_back(r); }
    if (feed_) {
        cursor_ = 0;
        for (size_t i = 0; i < rows_.size(); ++i)
            if (rows_[i].kind == Row::Kind::Item) { cursor_ = int(i); break; }
        return;
    }
    heading("achievements.notAchieved", progress_.notAchieved.size());
    if (progress_.notAchieved.empty()) note("achievements.allAchieved");
    for (const RaGameAchievement &a : progress_.notAchieved) { Row r; r.item = &a; rows_.push_back(r); }
    // The cursor starts on the first achievement (achieved, or else the first not achieved).
    cursor_ = 0;
    for (size_t i = 0; i < rows_.size(); ++i)
        if (rows_[i].kind == Row::Kind::Item) { cursor_ = int(i); break; }
}

int AchievementsList::moveCursor(int direction) {
    int i = cursor_;
    for (;;) {
        i += direction;
        if (i < 0 || i >= int(rows_.size())) return cursor_;
        if (rows_[size_t(i)].kind == Row::Kind::Item) return i;
    }
}

bool AchievementsList::handle(Event event) {
    if (!open_) return false;
    switch (event) {
        case Event::Up: cursor_ = moveCursor(-1); break;
        case Event::Down: cursor_ = moveCursor(1); break;
        case Event::Left:
        case Event::LetterPrev: for (int k = 0; k < std::max(1, visible_ - 1); ++k) cursor_ = moveCursor(-1); break;
        case Event::Right:
        case Event::LetterNext: for (int k = 0; k < std::max(1, visible_ - 1); ++k) cursor_ = moveCursor(1); break;
        case Event::Back: close(); break;
        default: break;
    }
    return true;
}

std::vector<ui::Hint> AchievementsList::hints() const {
    return {ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::Triggers, "hint.page"), ui::hint(ui::HintKey::B, "hint.back", true)};
}

void AchievementsList::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) {
    using namespace ui;
    const int headH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    const int smallH = p.lineHeight(FontRole::Regular, t.size(TextRole::Small));
    drawLabel(p, t, {area.x, area.y, area.w, headH}, progress_.title.empty() ? Text::key("achievements.title").str() : progress_.title, TextRole::Heading,
              TextTier::Primary, Align::Left, true);
    if (!feed_)
        drawLabel(p, t, {area.x, area.y + headH + t.px(4), area.w, smallH},
                  format("achievements.summary", {std::to_string(progress_.earned), std::to_string(progress_.total), std::to_string(progress_.pointsEarned),
                                                  std::to_string(progress_.pointsTotal)}),
                  TextRole::Small, TextTier::Muted);
    const Rect body{area.x, area.y + headH + smallH + t.px(26), area.w, std::max(0, area.h - headH - smallH - t.px(26))};

    const int a = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    const int b = p.lineHeight(FontRole::Regular, t.size(TextRole::Small));
    const int icon = t.px(64);
    const int itemH = std::max(a + b + t.px(18), icon + t.px(14)), headingH = a + t.px(18), noteH = b + t.px(10);
    auto heightOf = [&](const Row &r) { return r.kind == Row::Kind::Item ? itemH : r.kind == Row::Kind::Heading ? headingH : noteH; };

    // Keep the cursor row on screen: scroll_ is the first row drawn.
    scroll_ = std::max(0, std::min(scroll_, int(rows_.size()) - 1));
    if (cursor_ < scroll_) scroll_ = cursor_;
    for (;;) {
        int used = 0;
        for (int i = scroll_; i <= cursor_ && i < int(rows_.size()); ++i) used += heightOf(rows_[size_t(i)]);
        if (used <= body.h || scroll_ >= cursor_) break;
        ++scroll_;
    }
    // A heading directly above the first row shown is shown with it.
    while (scroll_ > 0 && rows_[size_t(scroll_ - 1)].kind != Row::Kind::Item && cursor_ - scroll_ < 2) --scroll_;

    int y = body.y, shown = 0;
    pending_ = false;
    p.pushClip(body.inset(-t.px(4)));
    for (int i = scroll_; i < int(rows_.size()); ++i) {
        const Row &r = rows_[size_t(i)];
        const int h = heightOf(r);
        if (y + h > body.bottom()) break;
        ++shown;
        if (r.kind == Row::Kind::Heading) {
            drawLabel(p, t, {body.x, y + t.px(6), body.w, a}, r.text.str(), TextRole::Body, TextTier::Muted, Align::Left, true);
        } else if (r.kind == Row::Kind::Note) {
            drawLabel(p, t, {body.x, y, body.w, b}, r.text.str(), TextRole::Small, TextTier::Faint);
        } else {
            const RaGameAchievement &ach = *r.item;
            const Rect row{body.x, y, body.w - scrollbarGutter(t), itemH - t.px(6)};
            if (i == cursor_ && focused_) drawSurface(p, t, row, SurfaceRole::Faint, t.px(Radius::row));
            const std::string pts = format(ach.points == 1 ? "achievements.pt" : "achievements.pts", {std::to_string(ach.points)});
            const int ptsW = labelWidth(p, t, pts, TextRole::Body) + t.px(24);
            const int pad = t.px(16);
            const bool done = r.achieved;
            // The badge (its grey twin while not achieved); until it has arrived a calm tile holds the place.
            const Rect pic{row.x + pad, y + (row.h - icon) / 2, icon, icon};
            ImagePtr badge;
            if (images_ && !ach.badge.empty()) badge = images_("Badge/" + ach.badge + (done ? ".png" : "_lock.png"));
            if (badge && badge->valid()) p.drawImage(*badge, pic, 255, t.px(Radius::chip));
            else { drawSurface(p, t, pic, SurfaceRole::Faint, t.px(Radius::chip)); if (images_ && !ach.badge.empty()) pending_ = true; }
            const int textX = pic.right() + pad;
            const int textY = y + (row.h - (a + b)) / 2;
            drawLabel(p, t, {textX, textY, row.right() - ptsW - textX, a}, ach.title, TextRole::Body, done ? TextTier::Primary : TextTier::Muted, Align::Left, done);
            drawLabelColor(p, t, {row.right() - ptsW, textY, ptsW - pad, a}, pts, TextRole::Body,
                           done ? (ach.hardcore ? t.tone(Tone::Warning) : t.tone(Tone::Done)) : t.text(TextTier::Muted), Align::Right);
            std::string second = ach.description;
            if (done && !ach.earned.empty()) second += (second.empty() ? "" : "  \xC2\xB7  ") + ach.earned;
            drawLabel(p, t, {textX, textY + a, row.right() - pad - textX, b}, second, TextRole::Small, done ? TextTier::Muted : TextTier::Faint);
        }
        y += h;
    }
    p.popClip();
    visible_ = std::max(1, shown);
    drawScrollbar(p, t, body, int(rows_.size()), shown, scroll_);
}

}  // namespace patsgui
