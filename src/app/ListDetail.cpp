#include "app/ListDetail.h"
#include "app/SystemNames.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "app/DetailView.h"
#include "app/PreviewSlot.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/DetailPanel.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/Grid.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

std::string ListDetail::ratingShort(const GameDetail &d) {
    if (d.rating.empty()) return std::string();
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", std::atof(d.rating.c_str()));
    return text;
}

std::string ListDetail::ratingValue(const GameDetail &d) {
    const std::string stars = ratingShort(d);
    if (stars.empty()) return std::string();
    return d.ratingVotes.empty() ? ui::format("detail.rating.value", {stars}) : ui::format("detail.rating.votes", {stars, d.ratingVotes});
}

std::string ListDetail::factsLine(const GameInfo &g, const GameDetail &d) {
    std::string players;
    if (!d.players.empty()) {   // "1" is one player, "1-2" and "2-4" are players
        const bool number = d.players.find_first_not_of("0123456789") == std::string::npos;
        players = ui::plural("detail.players", number ? std::atol(d.players.c_str()) : 2, {d.players});
    }
    return ui::joinParts({getSystemName(g.systemName, true), d.genre, d.year, players});
}

bool ListDetail::update(const GameRef &focused, float dt) {
    slot_.update(focused);
    bool moving = false;
    if (dwell_ < kBackdropDwell) {
        dwell_ += dt;
        if (dwell_ >= kBackdropDwell) moving = true;   // the cursor has rested: draw once more, which asks for the backdrop
    }
    if (backdrop_.image && backdrop_.level < 1.0f) { backdrop_.level = std::min(1.0f, backdrop_.level + dt / kBackdropSeconds); moving = true; }
    if (!placed_ || pos_ == target_) return moving;
    // Ease out: a fixed share of the remaining distance per second, so a held key glides on without lagging behind, and a short
    // step ends in a few frames. A long jump (a letter, a page) does not glide through hundreds of rows: it lands at once.
    const double gap = target_ - pos_;
    if (std::abs(gap) > kGlideMax || std::abs(gap) < 0.02) { pos_ = target_; return true; }
    pos_ += gap * (1.0 - std::exp(-double(dt) * kGlideSpeed));
    return true;
}

int ListDetail::move(int cursor, int count, int dx, int dy) const {
    if (dy != 0) cursor = ui::ListLayout::move(cursor, count, dy);
    if (dx != 0) cursor = ui::ListLayout::move(cursor, count, dx * (sliding_ ? kSlidingPage : list_.pageStep()));
    return cursor;
}

void ListDetail::readDetail(const GameInfo &g) {
    if (detailValid_ && detailRef_.system == g.ref.system && detailRef_.id == g.ref.id) return;
    detailRef_ = g.ref;
    detail_ = library_.detail(g.ref);
    detailValid_ = true;
}

void ListDetail::forecast(int cursor, int count, int width, int height, int bigAhead, int bigBehind, int smallForward,
                          const RowFn &row, ArtSize smallSize) {
    if (cursor != lastCursor_) {
        direction_ = cursor > lastCursor_ ? 1 : -1;
        lastCursor_ = cursor;
    }
    // The big covers (the focused game's size): the games in the direction the cursor moves, then a few behind it. The small ones
    // (the games the Sliding view shows after the focused one): the next games in list order, far beyond what is on screen, so a
    // fast run through the list does not outrun them. Nearest first; none of it is prioritised over the focused game's cover.
    const int steps = std::max({bigAhead, bigBehind, smallForward});
    for (int step = 1; step <= steps; ++step) {
        for (int side = 0; side < 2; ++side) {
            const bool ahead = side == 0;
            if (step <= (ahead ? bigAhead : bigBehind)) {
                const int index = cursor + (ahead ? direction_ : -direction_) * step;
                GameInfo g;
                if (index >= 0 && index < count && row(index, g)) {
                    // width and height given: the List view's cover at its slot's size; none: the prepared detail cover as it is
                    if (width > 0 && height > 0) library_.gameArtFit(g.ref, width, height, false);
                    else library_.gameArt(g.ref, ArtSize::Detail, false);
                }
            }
        }
        if (step <= smallForward && cursor + step < count) {
            GameInfo g;
            if (row(cursor + step, g)) library_.gameArt(g.ref, smallSize, false);
        }
    }
}

// ---- The Sliding view: the List view's details without the rows. Left, the game's details (title, facts, the Start button);
// right, the box art slider: the cover of the focused game large at the bottom left of that side (the preview video takes its
// place, as in the List view), the games that follow it rising behind it towards the top right, each a step further up and to the
// right and dimmer. Pressing Down brings the next one to the front. Nothing is scaled: the following games are the prepared grid
// covers. No animation: the view moves one game at a time.
void ListDetail::drawSliding(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, int count, int cursor, bool paneActive,
                             const RowFn &row, const PrepareFn &prepare) {
    using namespace ui;
    if (prepare) prepare(std::max(0, cursor - kSlidingBehind - 1), std::min(count, cursor + kSlidingForward + 1));
    GameInfo g;
    if (cursor < 0 || cursor >= count || !row(cursor, g)) return;
    readDetail(g);

    const int gap = t.px(Space::gap);
    // The details panel is narrower than the search field's left edge and starts lower than the page body: its top right
    // corner keeps a clear diagonal distance from the search field's bottom left corner above it.
    const bool compact = compactDisplay();   // compact display: a wider details column, smaller type, a focused cover that fits, fewer facts
    const int drop = compact ? 0 : t.px(44);
    const Rect left{area.x, area.y + drop, area.w * (compact ? 38 : 31) / 100, std::max(0, area.h - drop)};
    const Rect right{left.right() + gap * 2, area.y, std::max(0, area.right() - left.right() - gap * 2), area.h};

    // ---- Right: the slider. Every cover sits in a tile of a fixed size, like the Grid view's: a wide or a tall picture only
    // changes how much of its tile it fills, never the tile, so nothing in the view jumps from game to game.
    const std::string status = slot_.status();
    const int statusH = status.empty() ? 0 : p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(12);
    const Rect slot{right.x, right.y, right.w, std::max(0, right.h - statusH)};
    // The focused game's tile is the size of the prepared "detail" cover (689 x 624), which is loaded as it is: nothing is scaled,
    // neither the cover nor the video. Bottom left of the slider.
    const ArtBounds detailBounds = artBounds(ArtSize::Detail);
    // Compact: the cover gets the whole height of the slider (the video does too), anchored bottom left like the video.
    const int tileW = compact ? slot.w * 62 / 100 : std::min(slot.w, detailBounds.width);
    const int tileH = compact ? slot.h : std::min(slot.h, detailBounds.height);
    const Rect focus{slot.x, slot.bottom() - tileH, tileW, tileH};
    // The video gets a slot of its own, as big as the List view's: the player scales a video down to the slot it is told, and
    // scaling every frame is what made the video lag when the slot was only the cover's tile. A video is drawn at its own size,
    // anchored at the same bottom left corner as the tile, and may reach over the first following games.
    slot_.setSlotSize(slot.w, slot.h);
    // Compact: the 689 x 624 detail cover does not fit; the cover is asked for at the tile's own size, as the List view does.
    const PreviewSlot::Picture picture = compact ? slot_.pictureFit(g.ref, tileW, tileH, true, true) : slot_.picture(g.ref, ArtSize::Detail, true);

    // The following games, the farthest first so that each nearer one lies over it. Grid tiles on a curve: it leaves the focused
    // cover towards the right and bends upwards, like a logarithm turned on its side (x grows fast at first and then levels off,
    // y starts slowly and then climbs), so the line fills the slider's width and goes on upwards.
    const int tile = compact ? artBounds(ArtSize::Grid).width : t.px(artBounds(ArtSize::Grid).width);   // compact: the 128 px cover as it is
    const int x0 = focus.x + tileW - (compact ? 30 : t.px(60));
    const int bottom0 = slot.bottom() - (compact ? 24 : t.px(120));
    const int following = compact ? 5 : kSlidingFollowing;
    const double reachX = std::max(0, right.right() - tile - x0);
    const double reachY = std::max(0, bottom0 - tile - right.y);
    const double bend = 6.0;
    // The covers are asked for nearest first (the library queues them in the order asked), then drawn farthest first, so the next
    // game's cover arrives before the one behind it.
    std::vector<Art> arts(size_t(following) + 1);
    std::vector<bool> present(size_t(following) + 1, false);
    for (int k = 1; k <= following; ++k) {
        GameInfo n;
        if (cursor + k >= count || !row(cursor + k, n)) continue;
        arts[size_t(k)] = library_.gameArt(n.ref, ArtSize::Grid, false);
        present[size_t(k)] = true;
    }
    p.pushClip(right);
    for (int k = following; k >= 1; --k) {
        if (!present[size_t(k)]) continue;
        const Art &art = arts[size_t(k)];
        const double u = double(k - 1) / double(following - 1);
        const int dx = int(reachX * std::log(1.0 + u * bend) / std::log(1.0 + bend));
        const int dy = int(reachY * std::pow(u, 1.6));
        const Rect r{x0 + dx, bottom0 - dy - tile, tile, tile};
        const int alpha = std::max(70, 235 - (k - 1) * 22);
        if (art.image && art.image->valid()) {
            p.fillRoundedRect(r, t.px(Radius::panel), t.palette.backgroundLo);
            p.drawImage(*art.image, {r.x + (r.w - art.image->width()) / 2, r.y + (r.h - art.image->height()) / 2, art.image->width(), art.image->height()},
                        uint8_t(alpha), t.px(Radius::chip));
        } else {
            drawCoverPlaceholder(p, t, r, false);
            p.fillRoundedRect(r, t.px(Radius::panel), t.palette.background.withAlpha(uint8_t(255 - alpha)));   // dimmed like a cover
        }
    }
    p.popClip();
    Rect shown = focus;   // what the focused game occupies: the tile, or the video at its own size
    if (picture.image && picture.image->valid() && picture.video) {
        shown = {focus.x, slot.bottom() - picture.image->height(), picture.image->width(), picture.image->height()};
        PreviewSlot::drawPicture(p, t, shown, *picture.image, true);
    } else if (picture.image && picture.image->valid()) {
        Rect cover = PreviewSlot::pictureRectIn(focus, *picture.image);   // Full HD: centred in the tile, as it was
        if (compact) {                          // compact: bottom left, like the video
            cover.x = focus.x;
            cover.y = focus.bottom() - cover.h;
        }
        p.fillRoundedRect(cover, t.px(Radius::panel), t.palette.backgroundLo);
        PreviewSlot::drawPicture(p, t, cover, *picture.image, false);
        shown = cover;
    } else {
        // The big cover is not here yet (a fast run through the list outruns its decoding): the game's small cover, which the slider
        // showed a moment ago, stands in at its own size, never scaled. Only when there is none either is it the blue box.
        const Art small = library_.gameArt(g.ref, ArtSize::Grid, false);
        if (small.image && small.image->valid()) {
            p.fillRoundedRect(focus, t.px(Radius::panel), t.palette.backgroundLo);
            PreviewSlot::drawPicture(p, t, focus, *small.image, false);
        } else {
            // No cover yet: a box the size of the following games' tiles, in the middle of the tile. A box of the whole tile made the view jump
            // when a smaller cover arrived (and on every step of a fast run through games without covers).
            const int side = std::min({tile, focus.w, focus.h});
            drawCoverPlaceholder(p, t, {focus.x + (focus.w - side) / 2, focus.y + (focus.h - side) / 2, side, side}, false);
        }
    }
    if (!status.empty())
        drawStatus(p, t, focus.x, slot.bottom() + t.px(8), Tone::Neutral, status, TextRole::Body);
    slot_.noteSlot(shown);

    // ---- Left: the details.
    drawSurface(p, t, left, SurfaceRole::Faint, t.px(Radius::panel));
    const Rect in = left.inset(compact ? 10 : t.px(28));
    const int bodyH = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    const int btnH = compact ? p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + 10
                             : std::max(t.px(50), p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(16));
    const Rect button{in.x, in.bottom() - btnH, in.w, btnH};
    ActionButtonExtra startExtra;
    startExtra.icon = "play-fill";
    drawActionButton(p, t, button, Text::key("hint.startGame").str(), ButtonState::Ready, paneActive, startExtra);

    int y = in.y;
    const TextRole titleRole = compact ? TextRole::Body : TextRole::Heading;   // compact: the title at body size, two lines
    const int titleLines = 2;
    const int headingStep = p.lineHeight(FontRole::Bold, t.size(titleRole)) + t.px(Space::lineExtra);
    // The title always takes the room of two lines (as in the Game options), whatever its length, so the facts below do not move from game to game.
    drawTextBlock(p, t, {in.x, y, in.w, headingStep * titleLines}, detail_.info.title.empty() ? g.title : detail_.info.title,
                  titleRole, TextTier::Primary, true, titleLines);
    y += headingStep * titleLines + t.px(Space::titleGap);
    int limit = button.y - t.px(Space::gap);
    // The same parts as the Game options: system, genre and year in a line, the players and the rating as chips, and the small line of the rest
    // (the arcade core file, developer, publisher).
    DetailSubject facts;
    facts.subline = getSystemName(g.systemName, true);
    facts.sublineRest = ui::joinParts({detail_.genre, detail_.year});
    if (!detail_.players.empty()) {
        DetailChip c;
        c.icon = "person-fill";
        c.text = detail_.players;
        facts.chips.push_back(c);
    }
    const std::string stars = ratingShort(detail_);
    if (!stars.empty()) {
        DetailChip c;
        c.icon = "star-fill";
        c.text = stars;
        c.warm = true;
        facts.chips.push_back(c);
    }
    auto labeled = [](const char *key, const std::string &value) {
        return value.empty() ? std::string() : Text::key(key).str() + " " + value;
    };
    if (!compact) facts.techLine = ui::joinParts({labeled("sliding.core", detail_.coreFile), labeled("options.field.developer", detail_.developer),
                                                  labeled("options.field.publisher", detail_.publisher)});
    y = DetailView::drawHeader(p, t, in, y, facts);
    limit = DetailView::drawTechLine(p, t, in, y, limit, facts.techLine);
    if (!library_.gameInfoAvailable() && limit - y >= 6 * bodyH) {   // no game info on the card yet: say what it is and where to get it
        EmptyPageSpec notice;
        notice.icon = IconId::Download;
        notice.iconPx = 96;
        notice.tone = Tone::Action;
        notice.title = Text::key("sliding.noinfo.title");
        notice.why = Text::key("sliding.noinfo.why");
        notice.next = Text::key("sliding.noinfo.next");
        drawEmptyPage(p, t, {in.x, y, in.w, limit - y}, notice);
    }
    // While a video plays the decoder has the CPU to itself: no covers are loaded ahead then (the visible ones above are).
    if (!library_.preview().playing)
        forecast(cursor, count, 0, 0, kSlidingBigAhead, kSlidingBigBehind, kSlidingForward, row, ArtSize::Grid);
}

void ListDetail::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, int count, int cursor, bool paneActive,
                      const Options &o, const RowFn &row, const PrepareFn &prepare) {
    if (o.sliding != sliding_) { sliding_ = o.sliding; detailValid_ = false; }
    if (sliding_) { drawSliding(p, t, area, count, cursor, paneActive, row, prepare); return; }
    ui::GridListRects split = ui::splitGridList(t, area);
    // The centred, gliding list is for Full HD. The compact display (480p and 240 lines) draws a plain list, the cursor row like Settings.
    const bool plainList = compactDisplay();
    if (compactDisplay()) {   // compact display: a narrower list (2/5), the rest for the detail
        if (o.detailRect.w > 0) {
            split.list = area;
            split.detail = o.detailRect;
        } else {
            const int listW = plainList ? area.w / 2 : area.w * 9 / 20, gap = t.gap();   // 45 %: the focused title of the centred list is large; a plain list takes half
            split.list = {area.x, area.y, listW, area.h};
            split.detail = {area.x + listW + gap, area.y, area.w - listW - gap, area.h};
        }
    }
    const ui::Density density = ui::Density::Dense;
    const ui::Rect rows{split.list.x, split.list.y, split.list.w - ui::scrollbarGutter(t), split.list.h};
    const int pitch = ui::listItemPitch(t, false, density);
    list_.configure(rows, ui::listItemFrameHeight(t, false, density), pitch);
    if (plainList) {
        // Compact: a plain list from the top, one size for every row (the centred, gliding list wastes the little room there is).
        if (pendingTop_) { pendingTop_ = false; list_.ensureVisible(std::min(count - 1, cursor + list_.visibleRows() - 1)); }
        list_.ensureVisible(cursor);
        const int first = list_.scroll(), last = std::min(count, first + list_.visibleRows() + 1);
        if (prepare) prepare(first, last);
        p.pushClip(split.list.inset(-t.px(4)));
        for (int i = first; i < last; ++i) {
            GameInfo g;
            if (!row(i, g)) continue;
            ui::ListItemSpec spec;
            spec.kind = ui::ListItemKind::Entry;
            spec.favorite = g.favorite && o.favoriteMark;
            spec.title = ui::Text::data(g.title);
            ui::ListItemState st;
            st.cursor = i == cursor;
            st.paneActive = paneActive;
            ui::drawListItem(p, t, list_.row(i), spec, st);
        }
        ui::drawScrollbar(p, t, split.list, count, list_.visibleRows(), list_.scroll());
        p.popClip();
    }
    if (!plainList) {
    // An odd number of rows, so the cursor row has a middle to sit in (15 at 1080p).
    const int visible = list_.visibleRows() | 1;
    target_ = cursor;
    pendingTop_ = false;   // the cursor is always in the middle: a letter jump needs no row at the top
    if (!placed_) { pos_ = target_; placed_ = true; }

    // The rows that can be on screen: the middle one plus half the list each way, and one more at each end that glides in.
    const int half = visible / 2;
    const int first = std::max(0, int(std::floor(pos_)) - half - 1);
    const int last = std::min(count, int(std::ceil(pos_)) + half + 2);
    if (prepare) prepare(first, last);
    const int middleY = rows.y + rows.h / 2;
    const int frameH = ui::listItemFrameHeight(t, false, density);
    p.pushClip(split.list.inset(-t.px(4)));
    for (int i = first; i < last; ++i) {
        GameInfo g;
        if (!row(i, g)) continue;
        const double d = std::abs(double(i) - pos_);   // rows away from the middle
        const int y = middleY + int(std::lround((double(i) - pos_) * pitch)) - frameH / 2;
        ui::drawCenteredRow(p, t, {rows.x, y, rows.w, frameH}, g.title, g.favorite && o.favoriteMark, d, half, paneActive);
    }
    const int scroll = std::max(0, std::min(count - visible, cursor - half));
    ui::drawScrollbar(p, t, split.list, count, visible, scroll);
    p.popClip();
    }

    // The detail of the game under the cursor (looked up once per game, not per frame).
    GameInfo g;
    if (cursor < 0 || cursor >= count || !row(cursor, g)) return;
    readDetail(g);
    const std::string status = slot_.status();
    // The picture slot is the one the DetailPanel draws into; a video is never scaled, so the library is told how
    // big it may be. The cover is requested at the slot's own size, so it fills the slot (as Classic's detail panel).
    const ui::Rect slot = ui::detailPanelSlot(p, t, split.detail, !status.empty());
    slot_.setSlotSize(slot.w, slot.h);
    const PreviewSlot::Picture picture = slot_.pictureFit(g.ref, slot.w, slot.h);
    ui::DetailSpec ds;
    ds.art = picture.image;   // the video frame while a video plays
    // The game's own backdrop, faint behind the cover: loaded at half the panel's size (it is dim and soft anyway, and a full-size picture
    // would fill the image cache) and scaled up when drawn.
    if (g.ref.system != backdropRef_.system || g.ref.id != backdropRef_.id) {   // another game: no backdrop until the cursor rests on it
        backdropRef_ = g.ref;
        backdrop_ = Backdrop();
        dwell_ = 0;
    }
    if (dwell_ >= kBackdropDwell && !backdrop_.image)   // loaded at half the panel's size (dim and soft anyway; a full-size picture would fill the image cache)
        backdrop_.image = library_.gameBackground(g.ref, std::max(1, split.detail.w / 2), std::max(1, split.detail.h / 2)).image;
    ds.backdrops[0].image = backdrop_.image;
    ds.backdrops[0].level = uint8_t(255.0f * backdrop_.level);
    ds.artSquare = picture.video;
    if (!status.empty()) ds.status = ui::Text::data(status);
    ds.title = ui::Text::data(detail_.info.title.empty() ? g.title : detail_.info.title);
    ds.subtitle = ui::Text::data(factsLine(g, detail_));
    if (const std::string stars = ratingShort(detail_); !stars.empty()) {   // the rating is a star and the number, shorter than a word
        ds.subtitleTail = ui::Text::data(stars);
        ds.subtitleTailIcon = ui::IconId::Star;
    }
    ui::drawDetailPanel(p, t, split.detail, ds);
    slot_.noteSlot(slot);
    forecast(cursor, count, slot.w, slot.h, kForecastAhead, kForecastBehind, 0, row, ArtSize::Grid);
}

}  // namespace patsgui
