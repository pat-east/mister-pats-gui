// The Profile tab (0.9.1): the RetroAchievements account. Shown only while RetroAchievements is on and an account is signed in
// (State::hidden, refreshTabRow); far left in the top bar, first in the tab order, and the controller's Home button jumps here.
//
// The page shows the user, the points, and two lists from RetroAchievements: the games played last and the achievements earned last. They
// come from the Web API with the user's own key (Settings -> RetroAchievements -> Web API key); the host keeps the last answer and asks again
// only when this tab is opened and the answer is older than ten minutes, or on A. Nothing here asks the network while drawing.

#include <algorithm>
#include <string>
#include <vector>

#include "app/Tab.h"
#include "app/settings/RetroAchievementsService.h"
#include "app/settings/SettingsServices.h"
#include "ui-framework/kit/Components.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using State = RaProfile::State;

class ProfileTab : public TabView {
public:
    explicit ProfileTab(Services &s) : services_(s) {}

    void onShow() override {
        if (RetroAchievementsService *s = service()) s->refreshProfile(false);   // the host decides whether the saved answer is fresh
    }

    bool update(float) override {
        RetroAchievementsService *s = service();
        if (!s) return false;
        const RaProfile now = s->profile();
        const bool changed = now.state != seen_.state || now.fetchedAt != seen_.fetchedAt || now.games.size() != seen_.games.size() ||
                             now.achievements.size() != seen_.achievements.size() || now.points != seen_.points || now.message != seen_.message;
        seen_ = now;
        return changed;
    }

    bool handle(Event event) override {
        if (event != Event::Confirm) return false;
        RetroAchievementsService *s = service();
        if (!s || !s->hasApiKey()) return false;
        s->refreshProfile(true);
        return true;
    }

    std::vector<ui::Hint> hints() const override {
        RetroAchievementsService *s = service();
        if (!s || !s->hasApiKey()) return {};
        return {ui::hint(ui::HintKey::A, "hint.refresh", true)};
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) override {
        ui::PageHeaderSpec header;
        header.title = ui::Text::key("tab.profile");
        const RaProfile profile = service() ? service()->profile() : RaProfile();
        const ui::Rect body = ui::drawPageHeader(p, t, area, header);

        const RaAccount account = service() ? service()->account() : RaAccount();
        const int icon = t.px(96);
        drawWho(p, t, body, icon, account, profile);
        const ui::Rect lists{body.x, body.y + icon + t.px(28), body.w, body.h - icon - t.px(28)};

        if (profile.state == State::NeedsKey) {
            ui::drawEmptyState(p, t, lists, ui::Catalog::get().tr("profile.nokey.title"), ui::Catalog::get().tr("profile.nokey.why"),
                               ui::Catalog::get().tr("profile.nokey.next"));
            return;
        }
        int top = lists.y;
        if (profile.state == State::Failed) {
            const int line = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
            std::string text = profile.message.empty() ? ui::Catalog::get().tr("profile.failed") : profile.message;
            if (!profile.detail.empty()) text += "  (" + profile.detail + ")";
            ui::drawLabelColor(p, t, {lists.x, top, lists.w, line}, text, ui::TextRole::Small, t.tone(ui::Tone::Warning));
            top += line + t.px(12);
        } else if (profile.state == State::Loading || profile.state == State::Idle) {
            const int line = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
            ui::drawLabel(p, t, {lists.x, top, lists.w, line}, ui::Catalog::get().tr("profile.loading"), ui::TextRole::Small, ui::TextTier::Muted);
            top += line + t.px(12);
        }
        const int gap = t.px(48);
        const int leftW = (lists.w - gap) * 42 / 100;
        const ui::Rect left{lists.x, top, leftW, lists.bottom() - top};
        const ui::Rect right{lists.x + leftW + gap, top, lists.w - leftW - gap, lists.bottom() - top};
        drawGames(p, t, left, profile);
        drawAchievements(p, t, right, profile);
    }

private:
    RetroAchievementsService *service() const {
        return services_.settings ? usable(services_.settings->retroAchievementsService) : nullptr;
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
        const int blockH = nameH + t.px(6) + smallH;
        const int y = body.y + (icon - blockH) / 2;
        ui::drawLabel(p, t, {nameX, y, body.w - icon - t.px(24), nameH}, account.user.empty() ? ui::Catalog::get().tr("profile.noName") : account.user,
                      ui::TextRole::Heading, ui::TextTier::Primary);
        const long long points = profile.points >= 0 ? profile.points : account.score;
        const long long softcore = profile.softcore >= 0 ? profile.softcore : account.softcoreScore;
        std::string line = ui::Catalog::get().tr("profile.subtitle");
        if (points >= 0) line = ui::format("profile.points", {std::to_string(points), std::to_string(softcore < 0 ? 0 : softcore)});
        ui::drawLabel(p, t, {nameX, y + nameH + t.px(6), body.w - icon - t.px(24), smallH}, line, ui::TextRole::Small, ui::TextTier::Muted);
    }

    void columnTitle(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const char *key, int &y) {
        const int h = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Body));
        ui::drawLabel(p, t, {area.x, area.y, area.w, h}, ui::Catalog::get().tr(key), ui::TextRole::Body, ui::TextTier::Muted, ui::Align::Left, true);
        y = area.y + h + t.px(14);
    }

    void empty(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, int y, const char *key) {
        const int line = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
        ui::drawLabel(p, t, {area.x, y, area.w, line}, ui::Catalog::get().tr(key), ui::TextRole::Small, ui::TextTier::Faint);
    }

    void drawGames(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const RaProfile &profile) {
        int y = 0;
        columnTitle(p, t, area, "profile.games", y);
        if (profile.games.empty()) { empty(p, t, area, y, "profile.games.empty"); return; }
        const int a = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));
        const int b = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
        const int icon = t.px(48);
        const int rowH = std::max(a + b + t.px(16), icon + t.px(14));
        for (const RaRecentGame &g : profile.games) {
            if (y + std::max(a + b, icon) > area.bottom()) break;
            const ui::Rect pic{area.x, y, icon, icon};
            drawPicture(p, t, pic, g.icon);
            const int textX = pic.right() + t.px(16);
            const int textY = y + (icon - (a + b)) / 2;
            const std::string count = g.total > 0 ? std::to_string(g.earned) + " / " + std::to_string(g.total) : std::string();
            const int countW = count.empty() ? 0 : ui::labelWidth(p, t, count, ui::TextRole::Body) + t.px(16);
            ui::drawLabel(p, t, {textX, textY, area.right() - countW - textX, a}, g.title, ui::TextRole::Body, ui::TextTier::Primary);
            if (!count.empty()) ui::drawLabel(p, t, {area.right() - countW + t.px(16), textY, countW - t.px(16), a}, count, ui::TextRole::Body, ui::TextTier::Muted, ui::Align::Right);
            std::string second = g.console;
            if (!g.lastPlayed.empty()) second += (second.empty() ? "" : "  \xC2\xB7  ") + g.lastPlayed;
            ui::drawLabel(p, t, {textX, textY + a, area.right() - textX, b}, second, ui::TextRole::Small, ui::TextTier::Muted);
            y += rowH;
        }
    }

    void drawAchievements(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const RaProfile &profile) {
        int y = 0;
        columnTitle(p, t, area, "profile.achievements", y);
        if (profile.achievements.empty()) { empty(p, t, area, y, "profile.achievements.empty"); return; }
        const int a = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));
        const int b = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
        const int icon = t.px(64);
        const int rowH = std::max(a + 2 * b + t.px(18), icon + t.px(14));
        for (const RaRecentAchievement &ach : profile.achievements) {
            if (y + std::max(a + 2 * b, icon) > area.bottom()) break;
            const ui::Rect pic{area.x, y, icon, icon};
            drawPicture(p, t, pic, ach.badge.empty() ? std::string() : "Badge/" + ach.badge + ".png");
            const int textX = pic.right() + t.px(16);
            const int textY = y + (icon - (a + 2 * b)) / 2;
            const std::string pts = ui::format(ach.points == 1 ? "profile.pt" : "profile.pts", {std::to_string(ach.points)});
            const int ptsW = ui::labelWidth(p, t, pts, ui::TextRole::Body) + t.px(16);
            ui::drawLabel(p, t, {textX, textY, area.right() - ptsW - textX, a}, ach.title, ui::TextRole::Body, ui::TextTier::Primary, ui::Align::Left, true);
            ui::drawLabelColor(p, t, {area.right() - ptsW + t.px(16), textY, ptsW - t.px(16), a}, pts, ui::TextRole::Body,
                               ach.hardcore ? t.tone(ui::Tone::Warning) : t.tone(ui::Tone::Done), ui::Align::Right);
            ui::drawLabel(p, t, {textX, textY + a, area.right() - textX, b}, ach.description, ui::TextRole::Small, ui::TextTier::Muted);
            std::string third = ach.game;
            if (!ach.when.empty()) third += (third.empty() ? "" : "  \xC2\xB7  ") + ach.when;
            ui::drawLabel(p, t, {textX, textY + a + b, area.right() - textX, b}, third, ui::TextRole::Small, ui::TextTier::Faint);
            y += rowH;
        }
    }

    Services &services_;
    ui::IconPtr icon_;
    int iconSize_ = 0;
    RaProfile seen_;
};

void strings(ui::Catalog &c) {
    c.set("hint.refresh", "Refresh");
    c.set("profile.noName", "Not signed in");
    c.set("profile.subtitle", "RetroAchievements");
    c.set("profile.points", "{1} points  \xC2\xB7  {2} softcore points");
    c.set("profile.games", "Recent games");
    c.set("profile.achievements", "Recent achievements");
    c.set("profile.games.empty", "No games yet. Play a game with RetroAchievements on.");
    c.set("profile.achievements.empty", "No achievements yet. Your next one shows up here.");
    c.set("profile.pts", "{1} pts");
    c.set("profile.pt", "{1} pt");
    c.set("profile.loading", "Loading from RetroAchievements\xE2\x80\xA6");
    c.set("profile.failed", "RetroAchievements could not be reached. What is shown is from the last time.");
    c.set("profile.nokey.title", "Add your Web API key to see more");
    c.set("profile.nokey.why", "Your recent games and achievements come from RetroAchievements. They need your own Web API key (not your password).");
    c.set("profile.nokey.next", "Open Settings, RetroAchievements, Web API key. You find the key in your Control Panel on retroachievements.org (Web API Key).");
}

}  // namespace

PATSGUI_REGISTER_TAB(Tab::Profile, ProfileTab, strings);

}  // namespace patsgui
