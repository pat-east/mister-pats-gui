#include "ui-framework/kit/TabRow.h"

#include <algorithm>

#include "ui-framework/kit/Primitives.h"

namespace ui {

int tabRowHeight(Painter &p, const Theme &t) {
    return p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(2) + t.px(3);
}

int drawTabRow(Painter &p, const Theme &t, const Rect &area, const TabRowSpec &spec) {
    const int line = p.lineHeight(FontRole::Bold, t.size(TextRole::Body));
    int total = 0, activeX = 0, activeW = 0;
    for (size_t i = 0; i < spec.labels.size(); ++i) {
        const int w = labelWidth(p, t, spec.labels[i].str(), TextRole::Body, int(i) == spec.active);
        if (int(i) == spec.active) { activeX = total; activeW = w; }
        total += w + (i + 1 < spec.labels.size() ? t.px(36) : 0);
    }
    const int room = area.w - t.px(8);
    const bool scrolls = total > room;
    const int offset = scrolls ? std::min(std::max(0, activeX + activeW / 2 - room / 2), total - room) : 0;
    if (scrolls) p.pushClip({area.x, area.y, area.w, tabRowHeight(p, t)});
    int x = area.x + t.px(4) - offset;
    for (size_t i = 0; i < spec.labels.size(); ++i) {
        const std::string word = spec.labels[i].str();   // a copy: Text::str() may refer to a temporary
        const bool active = int(i) == spec.active;
        const int w = labelWidth(p, t, word, TextRole::Body, active);
        drawLabel(p, t, {x, area.y, w, line}, word, TextRole::Body, active ? TextTier::Primary : TextTier::Muted,
                  Align::Left, active);
        if (active) p.fillRoundedRect({x, area.y + line + t.px(2), w, t.px(3)}, t.px(2), spec.focused ? t.palette.focus : t.palette.textFaint);
        x += w + t.px(36);
    }
    if (scrolls) p.popClip();
    return tabRowHeight(p, t);
}

}  // namespace ui
