// The Profile tab (0.9.1, reworked 0.9.15): the RetroAchievements account. Shown only while RetroAchievements is on and an account is signed in
// (State::hidden, refreshTabRow); far left in the top bar, first in the tab order, and the controller's Home button jumps here.
//
// The page shows the user, the points and tiles with a detail: on the left the games played last as tiles (cover, name, "2 / 30" and a progress bar), on the right the
// full set of achievements of the focused game (AchievementsList, the same look as Game options -> Achievements). The set comes from the Web API
// by the game's RetroAchievements id (RetroAchievementsService::gameProgressById), so it works for every system. The first tile is the
// "Latest achievements" one (a trophy): the ones earned last across games. The data comes from the Web API with the user's own key (Settings ->
// RetroAchievements -> Web API key); the host keeps the last answer and asks again only when this tab is opened and the answer is older than ten
// minutes, or on Y. Nothing here asks the network while drawing; a game's set is asked only once the focus has rested on it for a moment.

#include <algorithm>
#include <string>
#include <vector>

#include "app/AchievementsList.h"
#include "app/GridPage.h"
#include "app/Tab.h"
#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SettingsServices.h"
#include "ui-framework/kit/Components.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using State = RaProfile::State;

class ProfileTab : public TabView {
public:
    explicit ProfileTab(Services &s) : services_(s) {
        detail_.setImages([this](const std::string &path) { return service() ? service()->image(path) : ui::ImagePtr(); });
    }

    void onShow() override {
        pane_ = Pane::List;
        userRefresh_ = false;
        cursor_ = -1;       // "Latest achievements", once the list is known
        grid_.reset();
        scrollRow_ = 0;
        forget();
        if (RetroAchievementsService *s = service()) s->refreshProfile(false);   // the host decides whether the saved answer is fresh
    }

    bool update(float dt) override {
        RetroAchievementsService *s = service();
        if (!s) return false;
        const RaProfile now = s->profile();
        {   // the saved sets of the listed games go into memory in the background: moving the focus over them shows the set at once
            std::string signature;
            for (const RaRecentGame &g : now.games) signature += std::to_string(g.gameId) + ",";
            if (signature != preloadedFor_) {
                preloadedFor_ = signature;
                std::vector<long long> ids;
                for (const RaRecentGame &g : now.games) ids.push_back(g.gameId);
                if (!ids.empty()) s->preloadGameSets(ids);
            }
        }
        if (now.state != State::Loading && now.state != State::Idle) userRefresh_ = false;   // the refresh the user asked for is over
        bool changed = now.state != seen_.state || now.fetchedAt != seen_.fetchedAt || now.games.size() != seen_.games.size() ||
                       now.achievements.size() != seen_.achievements.size() || now.points != seen_.points || now.message != seen_.message;
        seen_ = now;
        clampCursor(now);
        // The focus has to rest on a game for a moment before its set is asked: no request per cursor step.
        if (dwell_ < kDwell) {
            dwell_ += dt;
            if (dwell_ >= kDwell) changed = true;
        }
        if (syncDetail(now)) changed = true;
        // "Loading" on the right only when a first fetch really takes a while (a saved set, or a quick answer, never shows it).
        if (shownKey_ != kNone && status_.phase == RaGameProgress::Phase::Working) {
            const bool before = workingFor_ >= kLoadingAfter;
            workingFor_ += dt;
            if (!before && workingFor_ >= kLoadingAfter) changed = true;
        } else {
            workingFor_ = 0.0f;
        }
        // Pictures (badges, covers) arrive in the background. The host asks for a redraw when one does, but that is not relied on: while a picture
        // of what is on screen is missing, the page redraws twice a second (at most 20 s per focus, so a picture that never comes does not keep it busy).
        if ((detail_.imagesPending() || tilesPending_) && pollBudget_ > 0.0f) {
            pollBudget_ -= dt;
            pollClock_ += dt;
            if (pollClock_ >= 0.5f) { pollClock_ = 0.0f; changed = true; }
        }
        return changed;
    }

    void onHide() override { forget(); }

    bool handle(Event event) override {
        RetroAchievementsService *s = service();
        if (!s) return false;
        if (event == Event::Y) {
            if (!s->hasApiKey()) return false;
            s->refreshProfile(true);
            userRefresh_ = true;
            const RaProfile now = s->profile();
            if (cursor_ >= 0 && cursor_ < tileCount(now) && !isLatest(now, cursor_)) {   // the set of the focused game too
                const int game = gameOf(now, cursor_);
                if (game >= 0 && game < int(now.games.size())) s->refreshGameById(now.games[size_t(game)].gameId);
            }
            return true;
        }
        const RaProfile profile = s->profile();
        clampCursor(profile);
        if (pane_ == Pane::Detail) {
            const bool modal = compactDisplay();   // CRT: the achievements are a window over the tiles; B closes it (Left is for the list there)
            if (event == Event::Back || (!modal && event == Event::Left)) { pane_ = Pane::List; detail_.setFocused(false); return true; }
            if (event == Event::Right || event == Event::Confirm || (modal && event == Event::Left)) return true;
            return detail_.handle(event);
        }
        const int count = tileCount(profile);
        if (compactDisplay()) {   // CRT: four tiles in a row; A opens the achievements of the focused tile in a window
            switch (event) {
                case Event::Up: return moveCompact(profile, 0, -1);
                case Event::Down: return moveCompact(profile, 0, 1);
                case Event::Left: return moveCompact(profile, -1, 0);
                case Event::Right: return moveCompact(profile, 1, 0);
                case Event::LetterPrev: for (int k = 0; k < kCompactRows; ++k) moveCompact(profile, 0, -1); return true;
                case Event::LetterNext: for (int k = 0; k < kCompactRows; ++k) moveCompact(profile, 0, 1); return true;
                case Event::Confirm: openModal(profile); return true;
                default: return false;
            }
        }
        switch (event) {
            case Event::Up: return moveCursor(profile, 0, -1);
            case Event::Down: return moveCursor(profile, 0, 1);
            case Event::Left: return moveCursor(profile, -1, 0);
            case Event::Right: return moveCursor(profile, 1, 0);
            case Event::LetterPrev: for (int k = 0; k < std::max(1, grid_.visibleRows()); ++k) cursor_ = grid_.move(cursor_, count, 0, -1); forget(); syncDetail(profile); return true;
            case Event::LetterNext: for (int k = 0; k < std::max(1, grid_.visibleRows()); ++k) cursor_ = grid_.move(cursor_, count, 0, 1); forget(); syncDetail(profile); return true;
            case Event::Confirm:
                if (detail_.isOpen()) { pane_ = Pane::Detail; detail_.setFocused(true); }
                return true;
            default: return false;
        }
    }

    std::vector<ui::Hint> hints() const override {
        RetroAchievementsService *s = service();
        if (!s || !s->hasApiKey()) return {};
        if (pane_ == Pane::Detail)
            return {ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::Triggers, "hint.page"), ui::hint(ui::HintKey::B, "hint.back", true)};
        std::vector<ui::Hint> h{ui::hint(ui::HintKey::Dpad, "hint.move")};
        if (detail_.isOpen() || compactDisplay()) h.push_back(ui::hint(ui::HintKey::A, "hint.open", true));
        h.push_back(ui::hint(ui::HintKey::Y, "hint.refresh"));
        return h;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) override {
        ui::PageHeaderSpec header;
        header.title = ui::Text::key("tab.profile");
        const RaProfile profile = service() ? service()->profile() : RaProfile();
        const ui::Rect body = ui::drawPageHeader(p, t, area, header);

        const RaAccount account = service() ? service()->account() : RaAccount();
        const int icon = compactDisplay()   // compact: tall enough for the name and the points beside it
            ? p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading)) + t.px(4) + p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small))
            : t.px(72);
        drawWho(p, t, body, icon, account, profile);
        const int whoGap = compactDisplay() ? 6 : t.px(24);
        const ui::Rect lists{body.x, body.y + icon + whoGap, body.w, body.h - icon - whoGap};

        if (profile.state == State::NeedsKey) {
            ui::drawEmptyState(p, t, lists, ui::Catalog::get().tr("profile.nokey.title"), ui::Catalog::get().tr("profile.nokey.why"),
                               ui::Catalog::get().tr("profile.nokey.next"));
            return;
        }
        const bool haveData = !profile.games.empty() || hasLatest(profile);
        const bool waiting = profile.state == State::Loading || profile.state == State::Idle;
        if (!haveData && (waiting || profile.state == State::Failed)) {   // nothing to show yet: the state, large
            ui::EmptyPageSpec spec;
            spec.why = ui::Text::data("");   // an unset Text would draw the missing-key box
            if (waiting) {
                spec.title = ui::Text::key("profile.loading");
                spec.icon = ui::IconId::Clock;
                spec.tone = ui::Tone::Action;
            } else {
                spec.title = ui::Text::key("profile.failed.title");
                spec.why = profile.message.empty() ? ui::Text::key("profile.failed.why") : ui::Text::data(profile.message);
                spec.details = profile.detail;
                spec.icon = ui::IconId::Alert;
                spec.tone = ui::Tone::Warning;
            }
            spec.iconPx = 96;
            ui::drawEmptyPage(p, t, lists, spec);
            return;
        }
        int top = lists.y;
        // Old data is shown: one clear line above it, for a failure always, for "loading" only after the user asked (Refresh); the quiet refresh when the
        // tab opens is not announced, the page already shows what it has (also from the card).
        if (profile.state == State::Failed || (waiting && userRefresh_)) {
            const bool failed = profile.state == State::Failed;
            const int bannerH = std::max(p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body)), t.px(32));
            const int iconBox = t.px(32);
            const ui::Color tone = failed ? t.tone(ui::Tone::Warning) : t.tone(ui::Tone::Action);
            ui::drawIcon(p, failed ? ui::IconId::Alert : ui::IconId::Clock, {lists.x, top + (bannerH - iconBox) / 2, iconBox, iconBox}, tone, std::max(2, t.px(3)));
            std::string text = failed ? (profile.message.empty() ? ui::Catalog::get().tr("profile.failed") : profile.message + "  " + ui::Catalog::get().tr("profile.failed.old"))
                                      : ui::Catalog::get().tr("profile.loading");
            ui::drawLabelColor(p, t, {lists.x + iconBox + t.px(14), top, lists.w - iconBox - t.px(14), bannerH}, text, ui::TextRole::Body, tone);
            top += bannerH + t.px(16);
        }
        if (compactDisplay()) {
            clampCursor(profile);
            drawCompact(p, t, {lists.x, top, lists.w, lists.bottom() - top}, profile);
            return;
        }
        const int gap = t.px(compactDisplay() ? 16 : 48);
        const int leftW = (lists.w - gap) * (compactDisplay() ? 25 : 42) / 100;   // compact: the achievements get the room
        const ui::Rect left{lists.x, top, leftW, lists.bottom() - top};
        const ui::Rect right{lists.x + leftW + gap, top, lists.w - leftW - gap, lists.bottom() - top};
        clampCursor(profile);
        if (compactDisplay()) {   // compact: a panel around the tiles, so their scrollbar belongs to them and not to the achievements
            ui::drawSurface(p, t, left, ui::SurfaceRole::Faint, t.px(ui::Radius::panel));
            drawTiles(p, t, left.inset(6), profile);
        } else {
            drawTiles(p, t, left, profile);
        }
        drawDetail(p, t, right, profile);
    }

private:
    enum class Pane { List, Detail };
    static constexpr float kLoadingAfter = 1.5f;   // a first fetch that takes this long gets the "Loading" page
    static constexpr float kDwell = 0.25f;   // seconds the focus rests on a game before its achievements are asked

    RetroAchievementsService *service() const {
        return services_.settings ? usable(services_.settings->retroAchievementsService) : nullptr;
    }

    // The tiles: "Latest achievements" first (while there is any), then the games, newest first.
    static bool hasLatest(const RaProfile &profile) { return !profile.achievements.empty(); }
    static int tileCount(const RaProfile &profile) { return int(profile.games.size()) + (hasLatest(profile) ? 1 : 0); }
    static bool isLatest(const RaProfile &profile, int tile) { return hasLatest(profile) && tile == 0; }
    static int gameOf(const RaProfile &profile, int tile) { return tile - (hasLatest(profile) ? 1 : 0); }

    // ---- The CRT displays: the games are three tiles in a row, three rows, the first tile "Latest". A opens a window with the achievements.
    static constexpr int kCompactCols = 3, kCompactRows = 3;

    bool moveCompact(const RaProfile &profile, int dx, int dy) {
        const int count = tileCount(profile);
        if (count == 0) return true;
        int c = cursor_ < 0 ? 0 : cursor_;
        if (dx) c = std::max(0, std::min(count - 1, c + dx));
        if (dy) {
            const int next = c + dy * kCompactCols;
            c = next < 0 ? c : next >= count ? (c / kCompactCols < (count - 1) / kCompactCols ? count - 1 : c) : next;
        }
        if (c != cursor_) {
            cursor_ = c;
            forget();
            syncDetail(profile);
        }
        return true;
    }

    // A: the achievements of the focused tile, once its set is there (it is asked for at once; the window opens when it has arrived).
    void openModal(const RaProfile &profile) {
        dwell_ = kDwell;   // no waiting: the user asked for it
        syncDetail(profile);
        if (detail_.isOpen()) { pane_ = Pane::Detail; detail_.setFocused(true); }
    }

    void drawCompact(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const RaProfile &profile) {
        const int count = tileCount(profile);
        if (count == 0) { drawTiles(p, t, area, profile); return; }   // the empty page
        const int lineH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Body));
        const int footerH = lineH + 6;
        const int bar = ui::scrollbarGutter(t);
        const ui::Rect grid{area.x, area.y, area.w - bar, area.h - footerH};
        const int gap = 6;
        const int cellW = (grid.w - gap * (kCompactCols - 1)) / kCompactCols;
        const int cellH = (grid.h - gap * (kCompactRows - 1)) / kCompactRows;
        const int totalRows = (count + kCompactCols - 1) / kCompactCols;
        const int cursorRow = std::max(0, cursor_) / kCompactCols;
        if (cursorRow < scrollRow_) scrollRow_ = cursorRow;
        if (cursorRow >= scrollRow_ + kCompactRows) scrollRow_ = cursorRow - kCompactRows + 1;
        scrollRow_ = std::max(0, std::min(scrollRow_, std::max(0, totalRows - kCompactRows)));
        tilesPending_ = false;
        const bool active = pane_ == Pane::List;
        for (int r = 0; r < kCompactRows; ++r) {
            for (int c = 0; c < kCompactCols; ++c) {
                const int i = (scrollRow_ + r) * kCompactCols + c;
                if (i >= count) break;
                const ui::Rect cell{grid.x + c * (cellW + gap), grid.y + r * (cellH + gap), cellW, cellH};
                ui::drawSurface(p, t, cell, ui::SurfaceRole::Faint, t.px(ui::Radius::chip));
                const int pad = 5;
                const int pic = cellH - 2 * pad;
                const ui::Rect box{cell.x + pad, cell.y + pad, pic, pic};
                std::string sub;
                float progress = -1.0f;
                if (isLatest(profile, i)) {
                    const int side = std::max(8, pic - 10);
                    if (!trophy_ || trophySize_ != side) { trophy_ = ui::makeBootstrapIcon("trophy", side, side); trophySize_ = side; }
                    trophy_->draw(p, box.x + (pic - side) / 2, box.y + (pic - side) / 2, t.text(ui::TextTier::Muted));
                    sub = ui::Catalog::get().tr("profile.latest.short");
                } else {
                    const RaRecentGame &g = profile.games[size_t(gameOf(profile, i))];
                    ui::ImagePtr img = (!g.icon.empty() && service()) ? service()->image(g.icon) : ui::ImagePtr();
                    if (!img && !g.icon.empty()) tilesPending_ = true;
                    if (img && img->valid()) p.drawImage(*img, box, 255, t.px(ui::Radius::chip));
                    else ui::drawSurface(p, t, box, ui::SurfaceRole::Raised, t.px(ui::Radius::chip));
                    if (g.total > 0) { sub = std::to_string(g.earned) + "/" + std::to_string(g.total); progress = float(g.earned) / float(g.total); }
                }
                const int tx = box.right() + pad + 2;
                const ui::Rect text{tx, cell.y + pad, cell.right() - tx - pad, cellH - 2 * pad};
                const int subH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
                const int barH = 6;
                const int blockH = subH + (progress >= 0 ? barH + 4 : 0);
                const int y = text.y + (text.h - blockH) / 2;
                ui::drawLabel(p, t, {text.x, y, text.w, subH}, sub, ui::TextRole::Small, ui::TextTier::Primary);
                if (progress >= 0) {
                    const ui::Rect pb{text.x, y + subH + 4, text.w, barH};
                    ui::drawProgressBar(p, t, pb, progress, false);
                }
                if (i == cursor_) p.strokeRoundedRect(cell, t.px(ui::Radius::chip), 2, active ? t.palette.focus : t.palette.textMuted);
            }
        }
        if (totalRows > kCompactRows) ui::drawScrollbar(p, t, {grid.x, grid.y, grid.w + bar, grid.h}, totalRows, kCompactRows, scrollRow_);
        // The focused tile's name (the tiles are too small for it).
        std::string name = ui::Catalog::get().tr("profile.latest");
        if (cursor_ >= 0 && !isLatest(profile, cursor_) && gameOf(profile, cursor_) < int(profile.games.size()))
            name = profile.games[size_t(gameOf(profile, cursor_))].title;
        ui::drawLabel(p, t, {area.x, area.bottom() - lineH, area.w, lineH}, name, ui::TextRole::Body, ui::TextTier::Primary, ui::Align::Left, true);
        if (pane_ == Pane::Detail && detail_.isOpen()) drawModal(p, t);
    }

    void drawModal(ui::Painter &p, const ui::Theme &t) {
        const ui::Rect all = p.bounds();
        p.fillRect(all, ui::Color{0, 0, 0, 170});
        const ui::Rect panel = all.inset(std::max(12, all.w / 32));
        ui::drawSurface(p, t, panel, ui::SurfaceRole::Raised, t.px(ui::Radius::panel));
        const ui::Rect inner = panel.inset(14);
        detail_.draw(p, t, inner);   // the list has its own heading (the game's title)
    }

    // The cursor is a tile index; -1 = not set yet: the first tile, "Latest achievements" (else the first game).
    void clampCursor(const RaProfile &profile) {
        const int count = tileCount(profile);
        if (cursor_ >= 0 && cursor_ < count) return;
        const int first = count == 0 ? -1 : 0;
        if (first != cursor_) { cursor_ = first; forget(); }
    }

    bool moveCursor(const RaProfile &profile, int dx, int dy) {
        const int next = grid_.move(cursor_, tileCount(profile), dx, dy);
        if (next != cursor_) {
            cursor_ = next;
            forget();
            syncDetail(profile);   // "Latest achievements" is there at once; a game waits for its dwell
        }
        return true;
    }

    // The detail shows nothing until the new focus has been looked at (and, for a game, has rested for a moment).
    void forget() {
        detail_.close();
        detail_.setFocused(false);
        pane_ = Pane::List;
        shownKey_ = kNone;
        shownPhase_ = RaGameProgress::Phase::Unsupported;
        shownCount_ = -1;
        status_ = RaGameProgress();
        dwell_ = 0.0f;
        pollBudget_ = 20.0f;
    }

    // Puts what the focused tile stands for into the detail (and into status_ while there is no set to show). True when what is drawn changed.
    bool syncDetail(const RaProfile &profile) {
        if (cursor_ < 0 || cursor_ >= tileCount(profile)) return false;
        if (isLatest(profile, cursor_)) {
            const long long count = (long long)profile.achievements.size();
            if (shownKey_ == kLatest && shownCount_ == count && detail_.isOpen()) return false;
            RaGameProgress feed;
            feed.phase = RaGameProgress::Phase::Ready;
            feed.title = ui::Catalog::get().tr("profile.latest");
            for (const RaRecentAchievement &a : profile.achievements) {
                RaGameAchievement g;
                g.title = a.title;
                g.description = a.game;   // the game is what the list of the latest ones is about
                g.badge = a.badge;
                g.points = a.points;
                g.earned = a.when;
                g.hardcore = a.hardcore;
                feed.achieved.push_back(g);
            }
            detail_.open(feed, true);
            detail_.setFocused(pane_ == Pane::Detail);
            shownKey_ = kLatest;
            shownCount_ = count;
            return true;
        }
        const int game = gameOf(profile, cursor_);
        if (game < 0 || game >= int(profile.games.size()) || !service()) return false;
        const long long id = profile.games[size_t(game)].gameId;
        // A set that is in memory (read from the card in the background) is shown at once. Only the question to the network (the set may be older than ten
        // minutes) waits for the focus to rest on the game, so that moving over the tiles asks for nothing.
        RaGameProgress progress = id > 0 ? service()->peekGameById(id) : RaGameProgress();
        if (progress.phase != RaGameProgress::Phase::Ready) {
            if (dwell_ < kDwell) return false;
            progress = id > 0 ? service()->gameProgressById(id) : RaGameProgress();
        } else if (dwell_ >= kDwell) {
            service()->gameProgressById(id);   // stale (older than ten minutes): the network is asked, what is shown stays
        }
        if (id <= 0) progress.phase = RaGameProgress::Phase::NoSet;
        const long long count = progress.earned * 100000LL + progress.total;
        if (shownKey_ == id && shownPhase_ == progress.phase && shownCount_ == count) return false;
        shownKey_ = id;
        shownPhase_ = progress.phase;
        shownCount_ = count;
        status_ = progress;
        if (progress.phase == RaGameProgress::Phase::Ready) {
            detail_.open(progress);
            detail_.setFocused(pane_ == Pane::Detail);
            pollBudget_ = 20.0f;   // its badges are asked for now
        } else {
            detail_.close();
            if (pane_ == Pane::Detail) pane_ = Pane::List;
        }
        return true;
    }

    // A RetroAchievements picture in `box`, or a calm tile until it has arrived (or when there is none).
    void drawPicture(ui::Painter &p, const ui::Theme &t, const ui::Rect &box, const std::string &path) {
        ui::ImagePtr img;
        if (!path.empty() && service()) img = service()->image(path);
        if (img && img->valid()) p.drawImage(*img, box, 255, t.px(ui::Radius::chip));
        else ui::drawSurface(p, t, box, ui::SurfaceRole::Faint, t.px(ui::Radius::chip));
    }

    // The person, the name and the points.
    void drawWho(ui::Painter &p, const ui::Theme &t, const ui::Rect &body, int icon, const RaAccount &account, const RaProfile &profile) {
        if (!icon_ || iconSize_ != icon) { icon_ = ui::makeBootstrapIcon("person-circle", icon, icon); iconSize_ = icon; }
        ui::ImagePtr pic;
        if (!profile.userPic.empty() && service()) pic = service()->image(profile.userPic);
        if (pic && pic->valid()) p.drawImage(*pic, {body.x, body.y, icon, icon}, 255, icon / 2);   // the user's own picture, round
        else if (icon_) icon_->draw(p, body.x, body.y, t.text(ui::TextTier::Muted));
        const int nameX = body.x + icon + t.px(24);
        const int nameH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
        const int smallH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
        const int blockH = nameH + t.px(4) + smallH;
        const int y = body.y + (icon - blockH) / 2;
        ui::drawLabel(p, t, {nameX, y, body.w - icon - t.px(24), nameH}, account.user.empty() ? ui::Catalog::get().tr("profile.noName") : account.user,
                      ui::TextRole::Heading, ui::TextTier::Primary);
        const long long points = profile.points >= 0 ? profile.points : account.score;
        const long long softcore = profile.softcore >= 0 ? profile.softcore : account.softcoreScore;
        std::string line = ui::Catalog::get().tr("profile.subtitle");
        if (points >= 0) line = ui::format("profile.points", {std::to_string(points), std::to_string(softcore < 0 ? 0 : softcore)});
        ui::drawLabel(p, t, {nameX, y + nameH + t.px(4), body.w - icon - t.px(24), smallH}, line, ui::TextRole::Small, ui::TextTier::Muted);
    }

    // The tiles (GridPage, the same tiles as everywhere): "Latest achievements" first, then the recent games with a progress bar. The tile keeps its
    // outline while the set on the right is browsed, so the game it belongs to stays visible.
    void drawTiles(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const RaProfile &profile) {
        if (profile.games.empty() && !hasLatest(profile)) {
            ui::EmptyPageSpec spec;
            spec.title = ui::Text::key("profile.games.empty.title");
            spec.why = ui::Text::key("profile.games.empty");
            spec.icon = ui::IconId::Search;
            spec.iconPx = 96;
            ui::drawEmptyPage(p, t, area, spec);
            return;
        }
        GridPage::Options o;
        o.art = ArtSize::Home;      // three tiles in a row: room for the names
        if (compactDisplay()) o.artPx = 96;   // compact: the tile is the size of an RA game icon
        o.secondLine = true;        // "2 / 30" under the name
        o.favoriteMark = false;
        const int side = t.px(64);
        if (!trophy_ || trophySize_ != side) { trophy_ = ui::makeBootstrapIcon("trophy", side, side); trophySize_ = side; }
        tilesPending_ = false;
        grid_.draw(p, t, area, false, tileCount(profile), cursor_, true, o, [&](int i, bool, GridTile &tile) {
            if (isLatest(profile, i)) {
                tile.label = ui::Catalog::get().tr("profile.latest.short");
                tile.icon = trophy_;
                return true;
            }
            const RaRecentGame &g = profile.games[size_t(gameOf(profile, i))];
            tile.label = g.title;
            if (g.total > 0) {
                tile.sublabel = std::to_string(g.earned) + " / " + std::to_string(g.total);
                tile.progress = float(g.earned) / float(g.total);
            }
            if (!g.icon.empty() && service()) {
                tile.art.image = service()->image(g.icon);   // null until it has arrived: the calm placeholder
                if (!tile.art.image) tilesPending_ = true;
            }
            return true;
        });
    }

    // The detail: the set of the focused game (or the latest achievements), or a calm line while it is on its way.
    void drawDetail(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const RaProfile &profile) {
        if (detail_.isOpen()) { detail_.draw(p, t, area); return; }
        if (cursor_ < 0 || cursor_ >= tileCount(profile) || isLatest(profile, cursor_)) return;
        const RaRecentGame &g = profile.games[size_t(gameOf(profile, cursor_))];
        ui::EmptyPageSpec spec;
        spec.iconPx = 96;
        spec.why = ui::Text::data("");   // an unset Text would draw the missing-key box
        spec.extra = g.title;   // which game this is about, small
        if (shownKey_ == kNone || status_.phase == RaGameProgress::Phase::Working) {
            // The focus has just moved (or the answer is on its way): only the game's name, no "Loading" flash. The state page comes
            // when the fetch takes a while, or when the user asked for a refresh.
            if (shownKey_ == kNone || (workingFor_ < kLoadingAfter && !userRefresh_)) {
                const int headH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
                ui::drawLabel(p, t, {area.x, area.y, area.w, headH}, g.title, ui::TextRole::Heading, ui::TextTier::Primary, ui::Align::Left, true);
                return;
            }
            spec.title = ui::Text::key("profile.loading");
            spec.icon = ui::IconId::Clock;
            spec.tone = ui::Tone::Action;
        } else if (status_.phase == RaGameProgress::Phase::NoSet) {
            spec.title = ui::Text::key("profile.noset.title");
            spec.why = ui::Text::key("profile.noset");
            spec.icon = ui::IconId::Search;
        } else if (status_.phase == RaGameProgress::Phase::Failed) {
            spec.title = ui::Text::key("profile.game.failed");
            spec.why = ui::Text::data(status_.message);
            spec.details = status_.detail;
            spec.icon = ui::IconId::Alert;
            spec.tone = ui::Tone::Warning;
        } else {
            return;   // Unsupported: nothing to say
        }
        ui::drawEmptyPage(p, t, area, spec);
    }

    static constexpr long long kNone = -2, kLatest = -1;

    Services &services_;
    ui::IconPtr icon_, trophy_;
    int iconSize_ = 0, trophySize_ = 0;
    RaProfile seen_;
    AchievementsList detail_;
    Pane pane_ = Pane::List;
    int cursor_ = -1;                  // tile index (see tileCount); -1 = not set yet
    GridPage grid_;
    int scrollRow_ = 0;                // compact: the first tile row shown
    bool userRefresh_ = false;         // Refresh (Y) was pressed and the answer is not here yet: only then "Loading..." is shown above the tiles
    bool tilesPending_ = false;        // a cover of a tile on screen has not arrived yet
    float pollBudget_ = 20.0f, pollClock_ = 0.0f;   // seconds left to redraw for a missing picture; time since the last such redraw
    std::string preloadedFor_;         // the game ids the saved sets were preloaded for
    float workingFor_ = 0.0f;          // seconds the focused game's set has been on its way
    float dwell_ = 0.0f;               // seconds the focus has rested on this row
    long long shownKey_ = kNone;       // what the detail holds: kLatest, a game id, or kNone
    RaGameProgress::Phase shownPhase_ = RaGameProgress::Phase::Unsupported;
    long long shownCount_ = -1;
    RaGameProgress status_;            // the answer for the focused game while it is not Ready (the line the detail shows instead)
};

void strings(ui::Catalog &c) {
    c.set("hint.refresh", "Refresh");
    c.set("profile.noName", "Not signed in");
    c.set("profile.subtitle", "RetroAchievements");
    c.set("profile.points", "{1} points  \xC2\xB7  {2} softcore points");
    c.set("profile.latest", "Latest achievements");
    c.set("profile.latest.short", "Latest");
    c.set("profile.games.empty.title", "No games yet");
    c.set("profile.games.empty", "Play a game with RetroAchievements on. It shows up here.");
    c.set("profile.noset.title", "No achievements for this game");
    c.set("profile.noset", "RetroAchievements has no set of achievements for it.");
    c.set("profile.game.failed", "The achievements could not be loaded");
    c.set("profile.loading", "Loading from RetroAchievements\xE2\x80\xA6");
    c.set("profile.failed", "RetroAchievements could not be reached. What is shown is from the last time.");
    c.set("profile.failed.title", "RetroAchievements could not be reached");
    c.set("profile.failed.why", "Check the network connection. Your games and achievements show up as soon as it works.");
    c.set("profile.failed.old", "What is shown is from the last time.");
    c.set("profile.nokey.title", "Add your Web API key to see more");
    c.set("profile.nokey.why", "Your recent games and achievements come from RetroAchievements. They need your own Web API key (not your password).");
    c.set("profile.nokey.next", "Open Settings, RetroAchievements, Web API key. You find the key in your Control Panel on retroachievements.org (Web API Key).");
}

}  // namespace

PATSGUI_REGISTER_TAB(Tab::Profile, ProfileTab, strings);

}  // namespace patsgui
