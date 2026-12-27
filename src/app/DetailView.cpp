#include "app/DetailView.h"
#include "app/PreviewSlot.h"

#include <algorithm>

#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

using ui::Text;

}  // namespace

void DetailView::registerStrings(ui::Catalog &c) {
    c.set("detail.shots.loading", "Loading screenshots\xE2\x80\xA6");
    c.set("detail.shots.none", "No screenshots available");
    c.set("detail.hint.changeVersion", "Change version");
    c.set("detail.hint.achievements", "Show achievements");
    c.set("detail.hint.boxart", "Choose box art");
    c.set("detail.readMore", "Read more\xE2\x80\xA6");
    c.set("detail.hint.readMore", "Read more");
}

void DetailView::reset() {
    cursor_ = 0;
    selected_ = 0;
}

int DetailView::shownShots(const DetailSubject &s) const {
    return s.shotsPhase == ShotsPhase::Ready ? std::max(0, std::min(s.shotCount, kMaxShots)) : 0;
}

DetailView::Result DetailView::handle(Event event, const DetailSubject &s) {
    Result r;
    const int versions = int(s.versions.size());
    versionCount_ = versions;
    selected_ = versions > 0 ? std::max(0, std::min(selected_, versions - 1)) : 0;
    const int shots = shownShots(s);
    const bool achievements = s.achievementsShown && s.achievementsFocusable;
    const bool boxart = s.boxartShown;
    // The focus stops are the Start button (0), the Achievements row, the box art row and the screenshots; the ROM version is chosen on the Start button itself.
    if (cursor_ >= kShotBase && (!shotsFocusable(s) || cursor_ - kShotBase >= shots)) cursor_ = 0;
    if (cursor_ == kAchievements && !achievements) cursor_ = 0;
    if (cursor_ == kBoxart && !boxart) cursor_ = 0;
    if (cursor_ == kReadMore && !readMore_) cursor_ = 0;
    if (cursor_ != 0 && cursor_ != kAchievements && cursor_ != kBoxart && cursor_ != kReadMore && cursor_ < kShotBase) cursor_ = 0;
    switch (event) {
        case Event::Up:
            if (cursor_ == 0) {
                if (achievements) { cursor_ = kAchievements; r.used = true; }
                else if (boxart) { cursor_ = kBoxart; r.used = true; }
            } else if (cursor_ == kAchievements) { if (boxart) { cursor_ = kBoxart; r.used = true; } }
            else if (cursor_ >= kShotBase || cursor_ == kReadMore) { cursor_ = 0; r.used = true; }
            return r;
        case Event::Down:
            if (cursor_ == 0) {
                if (shotsFocusable(s)) { cursor_ = kShotBase; r.used = true; }
                else if (readMore_) { cursor_ = kReadMore; r.used = true; }   // no screenshots in the row: the button under the picture is next
            }
            else if (cursor_ == kAchievements) { cursor_ = 0; r.used = true; }
            else if (cursor_ == kBoxart) { cursor_ = achievements ? kAchievements : 0; r.used = true; }
            return r;
        case Event::Left:
            // "Read more..." stands under the picture, in the row of the screenshots and left of them: Left from the first screenshot reaches it.
            if (cursor_ == kShotBase && readMore_) { cursor_ = kReadMore; r.used = true; }
            else if (cursor_ > kShotBase) { --cursor_; r.used = true; }
            else if (cursor_ == 0 && versions > 1) {   // on the Start button: the ROM version it starts, stepped round
                selected_ = (selected_ + versions - 1) % versions;
                r.used = true;
                r.action = Action::VersionChosen;
                r.index = selected_;
            }
            return r;
        case Event::Right:
            if (cursor_ == kReadMore) { cursor_ = shotsFocusable(s) ? kShotBase : 0; r.used = true; }
            else if (cursor_ >= kShotBase && cursor_ - kShotBase + 1 < shots) { ++cursor_; r.used = true; }
            else if (cursor_ == 0 && versions > 1) {
                selected_ = (selected_ + 1) % versions;
                r.used = true;
                r.action = Action::VersionChosen;
                r.index = selected_;
            }
            return r;
        case Event::Y:   // the shortcut: the whole description, from wherever the focus is
            if (readMore_) { r.used = true; r.action = Action::ReadMore; }
            return r;
        case Event::Confirm:
            r.used = true;
            if (cursor_ >= kShotBase) { r.action = Action::ShowShot; r.index = cursor_ - kShotBase; }
            else if (cursor_ == kAchievements) { r.action = Action::Achievements; }
            else if (cursor_ == kBoxart) { r.action = Action::Boxart; }
            else if (cursor_ == kReadMore) { r.action = Action::ReadMore; }
            else { r.action = Action::Start; }
            return r;
        default:
            return r;
    }
}

std::vector<ui::Hint> DetailView::hints(const DetailSubject &s) const {
    std::vector<ui::Hint> o;
    o.push_back(ui::hint(ui::HintKey::UpDown, "hint.move"));
    if (onShot()) {
        o.push_back(ui::hint(ui::HintKey::LeftRight, "hint.browse"));
        o.push_back(ui::hint(ui::HintKey::A, "hint.viewShot", true));
    } else if (onButton()) {
        if (versionCount_ > 1) o.push_back(ui::hint(ui::HintKey::LeftRight, "detail.hint.changeVersion"));
        o.push_back(ui::hint(ui::HintKey::A, "hint.startGame", true));
    } else if (cursor_ == kAchievements) {
        o.push_back(ui::hint(ui::HintKey::A, "detail.hint.achievements", true));
    } else if (cursor_ == kBoxart) {
        o.push_back(ui::hint(ui::HintKey::A, "detail.hint.boxart", true));
    } else if (cursor_ == kReadMore) {
        o.push_back(ui::hint(ui::HintKey::A, "detail.hint.readMore", true));
    }
    if (readMore_ && cursor_ != kReadMore) o.push_back(ui::hint(ui::HintKey::Y, "detail.hint.readMore"));
    (void)s;
    return o;
}

int DetailView::drawHeader(ui::Painter &p, const ui::Theme &t, const ui::Rect &col, int y, const DetailSubject &s) {
    using namespace ui;
    const bool compact = t.compact();
    if (!s.subline.empty() || !s.sublineRest.empty()) {
        const TextRole role = compact ? TextRole::Small : TextRole::Body;
        const int h = p.lineHeight(FontRole::Regular, t.size(role)) + t.px(Space::lineExtra);
        int x = col.x;
        if (!s.sublineIcon.empty()) {
            const int side = p.lineHeight(FontRole::Regular, t.size(role));
            BootstrapIcon icon(s.sublineIcon, side, side);
            icon.draw(p, x, y + (h - side) / 2, t.text(TextTier::Muted));
            x += side + t.px(8);
        }
        if (!s.subline.empty()) {
            const int w = labelWidth(p, t, s.subline, role);
            drawLabel(p, t, {x, y, std::min(w + 2, std::max(0, col.right() - x)), h}, s.subline, role, TextTier::Primary);
            x += w + t.px(10);
        }
        if (!s.sublineRest.empty()) {
            const std::string rest = s.subline.empty() ? s.sublineRest : "\xC2\xB7  " + s.sublineRest;
            if (!s.subline.empty() && x + labelWidth(p, t, rest, role) > col.right()) {   // no room beside the system: the rest takes its own line
                y += h;
                drawLabel(p, t, {col.x, y, col.w, h}, s.sublineRest, role, TextTier::Muted);
            } else if (x < col.right()) {
                drawLabel(p, t, {x, y, col.right() - x, h}, rest, role, TextTier::Muted);
            }
        }
        y += h + t.px(8);
    }
    // The chips: one rounded tile each, an icon and its value.
    {
        const TextRole role = compact ? TextRole::Small : TextRole::Body;
        const int textH = p.lineHeight(FontRole::Regular, t.size(role));
        const int chipH = textH + t.px(compact ? 6 : 14);
        const int pad = t.px(compact ? 6 : 14);
        const int iconSide = textH;
        int x = col.x;
        bool any = false;
        for (const DetailChip &c : s.chips) {
            const std::string word = c.text.empty() ? c.label.str() : c.text;
            if (word.empty()) continue;
            const int w = pad + (c.icon.empty() ? 0 : iconSide + t.px(6)) + labelWidth(p, t, word, role) + pad;
            if (x + w > col.right() && x > col.x) break;   // no room: later chips are dropped, the first always shows
            const Rect r{x, y, w, chipH};
            drawSurface(p, t, r, SurfaceRole::Faint, chipH / 2);
            int tx = x + pad;
            if (!c.icon.empty()) {
                BootstrapIcon icon(c.icon, iconSide, iconSide);
                icon.draw(p, tx, y + (chipH - iconSide) / 2, c.warm ? t.palette.warning : t.text(TextTier::Muted));
                tx += iconSide + t.px(6);
            }
            drawLabel(p, t, {tx, y, r.right() - pad - tx, chipH}, word, role, TextTier::Primary);
            x += w + t.px(8);
            any = true;
        }
        if (any) y += chipH + t.px(12);
    }
    return y;
}

int DetailView::drawTechLine(ui::Painter &p, const ui::Theme &t, const ui::Rect &col, int y, int limit, const std::string &text) {
    using namespace ui;
    const int gap = t.px(Space::gap);
    if (text.empty()) return limit;
    // Technical details (disc ID, drive, developer, publisher): small and muted, just above the actions; two lines when there is room, else one (elided).
    const int line = p.lineHeight(FontRole::Regular, t.size(TextRole::Small)) + t.px(Space::lineExtra);
    int lines = std::min(2, int(wrapText(p, t, text, TextRole::Small, false, col.w).size()));
    while (lines > 1 && limit - y < lines * line + gap + line) --lines;
    if (limit - y < lines * line) return limit;
    drawTextBlock(p, t, {col.x, limit - lines * line, col.w, lines * line}, text, TextRole::Small, TextTier::Faint, false, lines);
    return limit - (lines * line + gap);
}

void DetailView::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const DetailSubject &s) {
    using namespace ui;
    const int bodyH = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    const int smallH = p.lineHeight(FontRole::Bold, t.size(TextRole::Small));
    const bool compact = t.compact();   // CRT: a narrower picture, the title and the overview in smaller type, so the text fits and can be read
    const int gap = t.px(Space::gap);

    // ---- Left: the picture and the preview's status line under it.
    const int statusH = bodyH;
    const int pictureW = compact ? area.w * 3 / 10 : std::min(t.px(744), area.w * 2 / 5);
    // CRT: the picture takes the upper part of the left column; the overview text stands below it (there is no room for it beside the facts).
    const bool under = (compact || s.overviewUnderPicture) && !s.overview.empty();   // the overview stands below the picture
    const int pictureH = under ? area.h * (compact ? 11 : 14) / 20 : std::max(0, area.h);
    picture_ = {area.x, area.y, pictureW, pictureH};
    drawSurface(p, t, picture_, SurfaceRole::Faint, t.px(Radius::row));
    if (s.picture && s.picture->valid()) {
        PreviewSlot::drawPicture(p, t, picture_, *s.picture, s.pictureIsVideo);   // the code redrawVideo() repeats per frame
    } else {
        p.pushClip(picture_);
        const Text &word = s.pictureLoading
            ? (s.pictureLoadingText.empty() ? Text::key("picture.loading") : s.pictureLoadingText)
            : (s.pictureNoneText.empty() ? Text::key("picture.none") : s.pictureNoneText);
        drawLabel(p, t, picture_.inset(t.px(16)), word.str(), TextRole::Body, TextTier::Muted, Align::Center);
        p.popClip();
    }
    if (!s.pictureStatus.empty()) {
        // The preview's status ("Video plays in: 5 s", "No video found") stands on the picture, on a dark band at its foot, so the layout around it
        // does not move when the text comes and goes.
        const int bandH = statusH + t.px(10);
        const Rect band{picture_.x, picture_.bottom() - bandH, picture_.w, bandH};
        p.pushClip(picture_);
        p.fillRect(band, Color{0, 0, 0, 190});
        drawLabel(p, t, band.inset(t.px(6)), s.pictureStatus, TextRole::Body, TextTier::Primary, Align::Center);
        p.popClip();
    }

    if (under) {
        const TextRole role = compact ? TextRole::Small : TextRole::Body;
        const int top = picture_.bottom() + t.px(8);
        const int line = p.lineHeight(FontRole::Regular, t.size(role)) + t.px(Space::lineExtra);
        const int room = area.bottom() - top;
        // The same row height as the buttons in the right column.
        const int buttonH = std::max(t.px(50), p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(16));
        readMore_ = false;
        if (room >= 2 * line) {
            int fit = room / line;
            // The text is cut short when it does not fit: a "Read more..." button below it (the focus reaches it with Left, from the right column)
            // opens the whole text.
            if (int(wrapText(p, t, s.overview, role, false, pictureW).size()) > fit && !s.readMoreLabel.empty() && room >= buttonH + t.px(8) + 2 * line) {
                readMore_ = true;
                fit = std::max(1, (room - buttonH - t.px(8)) / line);
            }
            drawTextBlock(p, t, {area.x, top, pictureW, room}, s.overview, role, TextTier::Muted, false, fit);
            if (readMore_) {
                ActionButtonExtra more;
                more.icon = "card-text";
                more.secondary = true;
                drawActionButton(p, t, {area.x, area.bottom() - buttonH, pictureW, buttonH}, s.readMoreLabel.str(), ButtonState::Ready,
                                 cursor_ == kReadMore, more);
            }
        }
    } else {
        readMore_ = false;
    }

    // ---- Right column, laid out from the bottom: the screenshot strip, then the Start button.
    const int rx = picture_.right() + (compact ? 14 : t.px(36));
    const Rect col{rx, area.y, std::max(0, area.right() - rx), area.h};
    int bottom = col.bottom();

    const int thumbGap = t.px(14);
    const int thumbW = (col.w - thumbGap * (kMaxShots - 1)) / kMaxShots;
    const int thumbH = compact ? std::min(thumbW * 9 / 16, 34) : thumbW * 9 / 16;   // CRT: a low strip, the room goes to the text
    const int shots = shownShots(s);
    if (s.shotsPhase != ShotsPhase::None) {
        const int frameOut = std::max(2, t.px(3));
        const Rect strip{col.x, bottom - thumbH, col.w, thumbH};
        bool anyHope = false;   // a thumbnail is on screen or on its way
        for (int i = 0; i < shots; ++i) {
            const Art a = s.shot ? s.shot(i, ArtSize::Grid) : Art();
            if ((a.image && a.image->valid()) || a.loading) anyHope = true;
        }
        if (shots > 0 && anyHope) {
            for (int i = 0; i < shots; ++i) {
                const Rect r{col.x + i * (thumbW + thumbGap), strip.y, thumbW, thumbH};
                drawSurface(p, t, r, SurfaceRole::Faint, t.px(Radius::chip));   // a calm tile until the picture arrives
                const Art a = s.shot ? s.shot(i, ArtSize::Grid) : Art();
                if (a.image && a.image->valid())
                    p.drawImage(*a.image, r.fitAspect(a.image->width(), a.image->height()), 255, t.px(Radius::chip));
                if (cursor_ == kShotBase + i) drawFocusFrame(p, t, r.inset(-frameOut), t.px(Radius::chip) + frameOut);
            }
        } else {
            // Nothing to show: say why in the one tile (no row of empty frames).
            drawSurface(p, t, strip, SurfaceRole::Faint, t.px(Radius::chip));
            const bool loading = s.shotsPhase == ShotsPhase::Searching || (shots > 0 && s.shotsPhase == ShotsPhase::Ready);
            drawLabel(p, t, strip, Text::key(loading ? "detail.shots.loading" : "detail.shots.none").str(),
                      TextRole::Small, TextTier::Muted, Align::Center);
        }
        bottom = strip.y - t.px(8);
        if (!s.shotsLabel.empty()) {
            bottom -= smallH;
            drawLabel(p, t, {col.x, bottom, col.w, smallH}, s.shotsLabel.str(), TextRole::Small, TextTier::Muted,
                      Align::Left, true);
            bottom -= t.px(8);
        } else {
            bottom -= t.px(4);
        }
    }
    // The Start button has the height of the rows above it (Achievements, Set different box art). With several ROM versions it names the one it starts
    // as its value, at the right (with its size) and wears chevrons: Left / Right step the version where the cursor is. One height for every game, so
    // the layout does not jump between games with and without versions.
    const int rowH = std::max(t.px(50), p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(16));
    const Rect button{col.x, bottom - rowH, col.w, rowH};
    ActionButtonExtra extra;
    versionCount_ = int(s.versions.size());
    if (s.versions.size() > 1) {
        const size_t shown = size_t(std::max(0, std::min(selected_, int(s.versions.size()) - 1)));
        extra.value = s.versions[shown];
        if (shown < s.versionSizes.size() && !s.versionSizes[shown].empty()) extra.value += "  \xC2\xB7  " + s.versionSizes[shown];
        extra.chevrons = true;
    }
    extra.icon = "play-fill";   // the split button, also while it is not ready
    drawActionButton(p, t, button, s.startLabel.str(), s.startReady ? ButtonState::Ready : ButtonState::Unavailable, cursor_ == 0, extra);
    int limit = button.y - gap;
    // The rows above the Start button are the same split button, quieter: an icon on a tint block, the label, a value at the right.
    if (s.achievementsShown) {   // the RetroAchievements row, just above the Start button
        const Rect row{col.x, limit + gap - t.px(10) - rowH, col.w, rowH};
        ActionButtonExtra ach;
        ach.icon = "trophy-fill";
        ach.value = s.achievementsValue;
        ach.secondary = true;
        drawActionButton(p, t, row, s.achievementsLabel.str(), s.achievementsFocusable ? ButtonState::Ready : ButtonState::Unavailable,
                         cursor_ == kAchievements && s.achievementsFocusable, ach);
        limit = row.y - gap;
    }
    if (s.boxartShown) {   // "Set different box art", above the Achievements row
        const Rect row{col.x, limit + gap - t.px(10) - rowH, col.w, rowH};
        ActionButtonExtra extra2;
        extra2.icon = "images";
        extra2.secondary = true;
        drawActionButton(p, t, row, s.boxartLabel.str(), ButtonState::Ready, cursor_ == kBoxart, extra2);
        limit = row.y - gap;
    }

    // ---- From the top: title, facts, versions or overview.
    int y = col.y;
    const TextRole titleRole = compact ? TextRole::Body : TextRole::Heading;
    const int headingStep = p.lineHeight(FontRole::Bold, t.size(titleRole)) + t.px(Space::lineExtra);
    y += drawTextBlock(p, t, {col.x, y, col.w, headingStep * 2}, s.title, titleRole, TextTier::Primary, true, 2);
    y += t.px(Space::titleGap);

    y = drawHeader(p, t, col, y, s);

    limit = drawTechLine(p, t, col, y, limit, s.techLine);

    std::vector<KeyValueEntry> facts;
    for (const DetailFact &f : s.facts) {
        if (f.value.empty() && f.valueText.empty()) continue;
        KeyValueEntry e;
        e.label = f.label;
        e.value = f.valueText.empty() ? Text::data(f.value) : f.valueText;
        facts.push_back(e);
    }
    const int topOfFacts = y;
    const bool listRoms = !s.versions.empty() && !compact;   // CRT: no list; the Start button names the chosen ROM / floppy / disc and Left / Right step it
    const int factsW = listRoms ? (facts.empty() ? 0 : col.w * 54 / 100) : col.w;   // the facts keep the left part; the ROMs are listed in the free space to their right
    if (!facts.empty()) y += drawKeyValueList(p, t, {col.x, y, factsW, std::max(0, limit - y)}, facts) + gap;
    if (listRoms) {
        const int listX = col.x + (facts.empty() ? 0 : factsW + t.px(36));
        const Rect area{listX, topOfFacts, std::max(0, col.right() - listX), std::max(0, limit - topOfFacts)};
        int ry = area.y;
        if (!s.versionsLabel.empty()) {   // the caption is a fact label ("Genre", "Developer"): the same size, tone and row, so it lines up with the first fact
            const int factRow = std::max(t.px(40), p.lineHeight(FontRole::Regular, t.size(TextRole::Body)) + t.px(12));
            drawLabel(p, t, {area.x, ry, area.w, factRow}, s.versionsLabel.str(), TextRole::Body, TextTier::Muted);
            ry += factRow;
        }
        const Density density = Density::Dense;
        const int rowH = listItemFrameHeight(t, false, density), pitch = listItemPitch(t, false, density);
        const int fit = std::max(1, (area.bottom() - ry + (pitch - rowH)) / pitch);
        const int count = int(s.versions.size());
        const int shown = std::max(0, std::min(selected_, count - 1));
        const int first = std::max(0, std::min(shown - fit / 2, count - fit));   // the chosen one stays in view
        p.pushClip(area.inset(-t.px(4)));
        for (int i = first; i < std::min(count, first + fit); ++i) {
            ListItemSpec item;
            item.kind = ListItemKind::Choice;   // a round mark for the one that starts, its size on the right
            item.title = Text::data(s.versions[size_t(i)]);
            item.detail = Text::data(std::string());   // an unset Text would draw the missing-key box
            item.checked = i == shown;
            item.status = Text::data(size_t(i) < s.versionSizes.size() ? s.versionSizes[size_t(i)] : std::string());
            ListItemState st;   // read-only: no cursor; Left / Right on the Start button move the mark
            // The round marks stand where the caption starts: the rows begin one row inset to the left of it, the sizes still end at the column's edge.
            const int inset = t.px(Space::inset);
            drawListItem(p, t, {area.x - inset, ry + (i - first) * pitch, area.w + inset, rowH}, item, st);
        }
        p.popClip();
    }

    int textLimit = limit;
    if (!s.warning.empty()) {   // the technical reason
        const int line = p.lineHeight(FontRole::Bold, t.size(TextRole::Body));
        drawStatus(p, t, col.x, limit - line, Tone::Warning, s.warning, TextRole::Body);
        textLimit = limit - line - gap;
    }

    const TextRole overviewRole = compact ? TextRole::Small : TextRole::Body;
    const int overviewH = compact ? p.lineHeight(FontRole::Regular, t.size(overviewRole)) : bodyH;
    if (!compact && !under && !s.overview.empty() && textLimit - y >= 2 * overviewH) {
        const int labelH = smallH + t.px(Space::lineExtra);
        if (!s.overviewLabel.empty() && !compact) {   // CRT: the text speaks for itself
            drawLabel(p, t, {col.x, y, col.w, labelH}, s.overviewLabel.str(), TextRole::Small, TextTier::Muted, Align::Left, true);
            y += labelH;
        }
        const int step = overviewH + t.px(Space::lineExtra);
        const int lines = std::max(1, (textLimit - y) / step);
        drawTextBlock(p, t, {col.x, y, std::min(col.w, t.px(900)), textLimit - y}, s.overview, overviewRole,
                      TextTier::Muted, false, lines);
    }
}

}  // namespace patsgui
