#include "ui-framework/kit/PageHeader.h"

#include <algorithm>

#include "ui-framework/kit/Buttons.h"
#include "ui-framework/kit/Icon.h"

namespace ui {

int pageHeaderHeight(const Theme &t) { return t.px(PageHeaderMetrics::height); }

Rect pageHeaderSearchRect(const Theme &t, const Rect &area) {
    // A compact display scales the design size down so far that the placeholder does not fit: it gets a share of the screen's width instead.
    const int w = t.compact() ? std::max(t.px(PageHeaderMetrics::fieldWidth), t.screenWidth() * 45 / 100) : t.px(PageHeaderMetrics::fieldWidth);
    const int h = t.px(PageHeaderMetrics::fieldHeight);
    return {t.screenWidth() / 2 - w / 2, area.y + (t.px(PageHeaderMetrics::rowHeight) - h) / 2, w, h};
}

namespace {
std::string actionKeyName(const Theme &t, HintKey key) {
    switch (key) {
        case HintKey::A: return buttonName(t.buttonLayout(), PadButton::A);
        case HintKey::B: return buttonName(t.buttonLayout(), PadButton::B);
        case HintKey::X: return buttonName(t.buttonLayout(), PadButton::X);
        case HintKey::Y: return buttonName(t.buttonLayout(), PadButton::Y);
        default: return "Start";
    }
}
}  // namespace

Rect pageHeaderActionRect(Painter &p, const Theme &t, const Rect &area, const PageHeaderSpec &spec) {
    if (!spec.hasAction) return {area.right(), area.y, 0, 0};
    const int h = std::min(t.px(PageHeaderMetrics::rowHeight), p.lineHeight(FontRole::Bold, t.size(TextRole::Heading)) + t.px(8));
    const int icon = std::max(12, h * 55 / 100);
    const std::string key = "(" + actionKeyName(t, spec.actionKey) + ")";
    const int w = t.px(12) + icon + t.px(8) + labelWidth(p, t, spec.actionLabel.str(), TextRole::Body, true) + t.px(12) +
                  labelWidth(p, t, key, TextRole::Small, true) + t.px(20);
    return {area.right() - w, area.y + (t.px(PageHeaderMetrics::rowHeight) - h) / 2, w, h};
}

Rect drawPageHeader(Painter &p, const Theme &t, const Rect &areaIn, const PageHeaderSpec &spec) {
    const int headerH = pageHeaderHeight(t), rowH = t.px(PageHeaderMetrics::rowHeight);
    // The action button takes the right end of the row; the title, the field and the info share what is left of it.
    Rect area = areaIn;
    const Rect action = pageHeaderActionRect(p, t, areaIn, spec);
    if (spec.hasAction) {
        const ButtonColors colors = readyButtonColors(t.palette);
        const bool focused = spec.actionFocused && spec.actionReady;
        const Color fill = spec.actionReady ? (focused ? colors.fill : Color::lerp(t.palette.surfaceHi, colors.fill, 0.35f))
                                            : Color::lerp(t.palette.surfaceHi, Color::rgb(0xFFFFFF), 0.06f);
        const Color ink = spec.actionReady ? (focused ? colors.text : t.palette.textPrimary) : t.text(TextTier::Muted);
        p.fillRoundedRect(action, action.h / 2, fill);
        if (focused) p.strokeRoundedRect(action, action.h / 2, std::max(1, t.px(Stroke::focus)), t.palette.focus);
        const int icon = std::max(12, action.h * (t.compact() ? 70 : 55) / 100);
        BootstrapIcon glyph(spec.actionIcon.c_str(), icon, icon);
        glyph.drawIn(p, {action.x + t.px(12), action.y + (action.h - icon) / 2, icon, icon}, ink);
        const std::string label = spec.actionLabel.str();
        const int lw = labelWidth(p, t, label, TextRole::Body, true);
        drawLabelColor(p, t, {action.x + t.px(12) + icon + t.px(8), action.y, lw, action.h}, label, TextRole::Body, ink, Align::Left, true);
        const int kx = action.x + t.px(12) + icon + t.px(8) + lw + t.px(12);
        drawLabelColor(p, t, {kx, action.y, action.right() - kx - t.px(10), action.h}, "(" + actionKeyName(t, spec.actionKey) + ")", TextRole::Small, ink,
                       Align::Left, true);
        area.w = std::max(0, action.x - t.px(PageHeaderMetrics::sideGap) - area.x);
    }
    const int gap = t.px(PageHeaderMetrics::sideGap);
    const std::string &title = spec.title.str();
    const std::string &info = spec.info.str();
    const bool hasTitle = !spec.title.empty(), hasInfo = !spec.info.empty();

    Rect titleArea{area.x, area.y, 0, rowH}, infoArea{area.right(), area.y, 0, rowH};
    if (spec.hasSearch) {
        // The field sits in the middle; the title and the info share what is left of each side.
        const Rect field = pageHeaderSearchRect(t, area);
        titleArea.w = std::max(0, field.x - gap - area.x);
        infoArea.w = std::max(0, area.right() - (field.right() + gap));
        infoArea.x = area.right() - infoArea.w;

        TextFieldSpec f;
        f.placeholder = spec.search.placeholder;
        f.value = spec.search.value;
        f.focused = spec.search.focused;
        drawTextField(p, t, field, f);
    } else {
        // No field: the info elides first (down to a third of the row), then the title.
        const int total = area.w;
        const int infoWant = hasInfo ? labelWidth(p, t, info, TextRole::Body) : 0;
        const int titleWant = hasTitle ? labelWidth(p, t, title, TextRole::Heading, true) : 0;
        const int infoW = hasInfo ? std::min(infoWant, std::max(total / 3, total - titleWant - gap)) : 0;
        infoArea.w = infoW;
        infoArea.x = area.right() - infoW;
        titleArea.w = total - infoW - (infoW > 0 ? gap : 0);
    }
    // The compact display: a title that does not fit in the heading size is drawn smaller rather than cut ("All gam...").
    const TextRole titleRole = t.compact() && hasTitle && labelWidth(p, t, title, TextRole::Heading, true) > titleArea.w ? TextRole::Body : TextRole::Heading;
    if (hasTitle && titleArea.w > 0)
        drawLabel(p, t, titleArea, title, titleRole, TextTier::Primary, Align::Left, true);
    if (hasInfo && infoArea.w > 0)
        drawLabel(p, t, infoArea, info, TextRole::Body, TextTier::Faint, Align::Right);

    return {areaIn.x, areaIn.y + headerH, areaIn.w, std::max(0, areaIn.h - headerH)};
}

}  // namespace ui
