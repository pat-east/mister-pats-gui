#include <algorithm>

#include "ui-framework/kit/Components.h"

namespace ui {

namespace {

// Tones on the top bar: the bar stays dark in light mode, so the surface tones (made for light panels) would
// not be readable there; it uses its own light tones instead.
Color barTone(const Theme &t, Tone tone) {
    if (!t.palette.topBarSolid) return t.tone(tone);
    switch (tone) {
        case Tone::Warning: return Color::rgb(0xFFC857);
        case Tone::Error:   return Color::rgb(0xFF8F85);
        default:            return t.palette.topBarFocus;
    }
}

// The column widths of an item's rows: label, value, note.
struct RowColumns { int label = 0, value = 0, note = 0; int gap = 0; int total() const { return label + gap + value + (note ? gap / 2 + note : 0); } };
RowColumns rowColumns(Painter &p, const Theme &t, const NavItemSpec &item) {
    RowColumns c;
    c.gap = t.px(10);
    for (const NavRow &r : item.rows) {
        c.label = std::max(c.label, labelWidth(p, t, r.label.str(), TextRole::Small));
        c.value = std::max(c.value, labelWidth(p, t, r.value.str(), TextRole::Small));
        c.note = std::max(c.note, labelWidth(p, t, r.note.str(), TextRole::Small));
    }
    return c;
}

int navItemWidth(Painter &p, const Theme &t, const NavItemSpec &item) {
    const TextRole role = item.isClock ? TextRole::Clock : TextRole::Body;
    int w = labelWidth(p, t, item.primary.str(), role, item.isClock);
    if (!item.rows.empty()) return std::max(w, rowColumns(p, t, item).total());
    if (!item.secondary.empty()) w = std::max(w, labelWidth(p, t, item.secondary.str(), TextRole::Small));
    if (item.icon != IconId::None) w += t.px(20) + t.px(10);
    return w;
}

// Draws one nav item with its top at `y`; `x` is the left edge of the item.
void drawNavItem(Painter &p, const Theme &t, int x, int y, int width, const NavItemSpec &item, Align align) {
    const TextRole role = item.isClock ? TextRole::Clock : TextRole::Body;
    const bool bold = item.isClock;
    const Color primaryColor = item.tone == Tone::Neutral ? t.palette.topBarText : barTone(t, item.tone);
    int textX = x, textW = width;
    if (item.icon != IconId::None) {
        const int icon = t.px(20);
        const int line = p.lineHeight(bold ? FontRole::Bold : FontRole::Regular, t.size(role));
        drawIcon(p, item.icon, {align == Align::Right ? x + width - icon : x, y + (line - icon) / 2, icon, icon},
                 item.tone == Tone::Neutral ? t.palette.topBarMuted : barTone(t, item.tone), std::max(2, t.px(2)));
        const int used = icon + t.px(10);
        textW -= used;
        if (align != Align::Right) textX += used;
    }
    const int lineA = p.lineHeight(bold ? FontRole::Bold : FontRole::Regular, t.size(role));
    if (!item.rows.empty()) {
        // A list: the title and the columns share the item's left edge, so the rows line up under it.
        drawLabelColor(p, t, {x, y, width, lineA}, item.primary.str(), role, primaryColor, Align::Left, bold);
        const RowColumns c = rowColumns(p, t, item);
        const int lineH = p.lineHeight(FontRole::Regular, t.size(TextRole::Small));
        const int firstY = y + lineA + t.px(6);
        const int limitY = t.topBarHeight() + t.marginY() - t.px(4);   // the empty margin under the bar
        size_t room = limitY > firstY ? size_t((limitY - firstY) / std::max(1, lineH)) : 0;
        size_t count = std::min(room, item.rows.size());
        const bool cut = count < item.rows.size();
        if (cut && count > 0) --count;   // the last line says that more exist
        const int valueX = x + c.label + c.gap, noteX = valueX + c.value + c.gap / 2;
        int rowY = firstY;
        for (size_t i = 0; i < count; ++i) {
            const NavRow &r = item.rows[i];
            const Color color = r.tone == Tone::Neutral ? t.palette.topBarMuted : barTone(t, r.tone);
            drawLabelColor(p, t, {x, rowY, c.label, lineH}, r.label.str(), TextRole::Small, color, Align::Left);
            drawLabelColor(p, t, {valueX, rowY, c.value, lineH}, r.value.str(), TextRole::Small, color, Align::Right);
            if (c.note) drawLabelColor(p, t, {noteX, rowY, c.note, lineH}, r.note.str(), TextRole::Small, color, Align::Left);
            rowY += lineH;
        }
        if (cut) drawLabelColor(p, t, {x, rowY, c.label, lineH}, "...", TextRole::Small, t.palette.topBarMuted, Align::Left);
        return;
    }
    drawLabelColor(p, t, {textX, y, textW, lineA}, item.primary.str(), role, primaryColor, align, bold);
    if (!item.secondary.empty()) {
        const int lineB = p.lineHeight(FontRole::Regular, t.size(TextRole::Small));
        drawLabelColor(p, t, {textX, y + lineA + t.px(6), textW, lineB}, item.secondary.str(), TextRole::Small,
                       t.palette.topBarMuted, align);
    }
}

}  // namespace

void drawShellOverlayNote(Painter &p, const Theme &t, const ShellSpec &spec) {
    if (!t.noBottomBar()) return;
    for (const FooterTextSpec &f : spec.footer) {
        if (f.overlayText.empty()) continue;
        const TextRole role = TextRole::Small;
        const Rect all = p.bounds();
        const int pad = 5, iconSize = 14, iconGap = 5;   // real pixels: the screen it is for is a 240 line one
        const std::string text = f.overlayText.str();
        const int textW = labelWidth(p, t, text, role);
        const int h = p.lineHeight(FontRole::Regular, t.size(role)) + 2 * pad;
        const int w = pad + iconSize + iconGap + textW + pad;
        const Rect box{all.w - 6 - w, all.h - 4 - h, w, h};   // a small chip, so the text reads over any picture
        p.fillRoundedRect(box, 5, t.palette.background.withAlpha(235));
        const Color c = t.tone(Tone::Warning);
        drawIcon(p, IconId::Alert, {box.x + pad, box.y + (h - iconSize) / 2, iconSize, iconSize}, c, 2);
        drawLabelColor(p, t, {box.x + pad + iconSize + iconGap, box.y, textW, h}, text, role, t.text(TextTier::Primary), Align::Left);
        return;
    }
}

void drawShellBottomBar(Painter &p, const Theme &t, const ShellSpec &spec) {
    if (t.noBottomBar()) return;
    const TextRole footRole = TextRole::Small;   // (compact display: Small has a floor of 14 px in the theme)
    const Rect all = p.bounds();
    const int W = all.w, H = all.h;
    const int marginX = t.marginX();
    // bottom bar: the static footer on the right, the help on the left. The footer is one right-aligned line (the framework demo), or the
    // small two-line grid of the application (any text with line 1): a label column, then the items of each line left-aligned.
    const int barTop = H - t.bottomBarHeight();
    const int gap = t.px(Space::gap);
    const int iconSize = t.px(18), iconGap = t.px(8);
    bool twoLines = false;
    for (const FooterTextSpec &f : spec.footer) twoLines = twoLines || f.line == 1;
    // The footer never takes more than half the bar from the help; the compact display has no help line, so it may take three quarters
    // (a longer address or a third storage volume then does not turn the address into "...").
    const int maxWidth = t.compact() ? W * 3 / 4 : W / 2;
    int footerStart = W - marginX;

    if (!twoLines) {
        auto itemWidth = [&](const FooterTextSpec &f) {
            return labelWidth(p, t, f.text.str(), footRole) + (f.icon != IconId::None ? iconSize + iconGap : 0);
        };
        int x = W - marginX;
        bool cut = false;
        for (size_t i = spec.footer.size(); i-- > 0;) {
            const FooterTextSpec &f = spec.footer[i];
            const int w = itemWidth(f);
            if ((W - marginX) - (x - w) > maxWidth) { cut = true; break; }
            const Color c = f.tone == Tone::Neutral ? t.text(TextTier::Muted) : t.tone(f.tone);
            int textX = x - w, textW = w;
            if (f.icon != IconId::None) {
                drawIcon(p, f.icon, {textX, barTop + (t.bottomBarHeight() - iconSize) / 2, iconSize, iconSize}, c, std::max(2, t.px(2)));
                textX += iconSize + iconGap;
                textW -= iconSize + iconGap;
            }
            drawLabelColor(p, t, {textX, barTop, textW, t.bottomBarHeight()}, f.text.str(), footRole, c, Align::Right);
            x -= w + gap;
        }
        if (cut) {
            const int w = labelWidth(p, t, "...", footRole);
            drawLabelColor(p, t, {x - w, barTop, w, t.bottomBarHeight()}, "...", footRole, t.text(TextTier::Muted), Align::Right);
            x -= w + gap;
        }
        footerStart = x + gap;
    } else {
        const int labelGap = t.px(18), partGap = t.px(8), barW = t.px(56), barH = std::max(4, t.px(6));
        const int lineH = p.lineHeight(FontRole::Regular, t.size(footRole));
        const int rowH = lineH + t.px(6);
        const int blockTop = barTop + (t.bottomBarHeight() - 2 * rowH) / 2;
        auto textWidth = [&](const FooterTextSpec &f) { return labelWidth(p, t, f.text.str(), footRole); };
        // The value's width is the widest it can be (valueSample), so a changing value never moves anything.
        auto valueWidth = [&](const FooterTextSpec &f) {
            return std::max(f.value.empty() ? 0 : labelWidth(p, t, f.value.str(), footRole),
                            f.valueSample.empty() ? 0 : labelWidth(p, t, f.valueSample.str(), footRole));
        };
        // The width of an item with the text and the value at the given widths (its own for a free item, the column's for a leading item).
        auto widthWith = [&](const FooterTextSpec &f, int textW, int valueW) {
            int w = textW;
            if (f.icon != IconId::None) w += iconSize + iconGap;
            if (f.bar >= 0.0f) w += partGap + barW;
            if (!f.value.empty()) w += partGap + valueW;
            return w;
        };
        auto itemWidth = [&](const FooterTextSpec &f) { return widthWith(f, textWidth(f), valueWidth(f)); };
        auto before = [&](const FooterTextSpec &f) { return f.spaceBefore > 0 ? t.px(f.spaceBefore) : gap; };
        // The free items of each line and the leading column (without the label), and the label column width.
        std::vector<const FooterTextSpec *> items[2];
        std::vector<const FooterTextSpec *> lead;   // the leading items of both lines
        const FooterTextSpec *labels[2] = {nullptr, nullptr};
        for (const FooterTextSpec &f : spec.footer) {
            const int line = f.line == 1 ? 1 : 0;
            if (f.label) { if (!labels[line]) labels[line] = &f; }
            else if (f.leading) lead.push_back(&f);
            else items[line].push_back(&f);
        }
        int leadText = 0, leadValue = 0, leadWidth = 0, leadGap = 0;
        for (const FooterTextSpec *f : lead) {
            leadText = std::max(leadText, textWidth(*f));
            leadValue = std::max(leadValue, valueWidth(*f));
        }
        for (const FooterTextSpec *f : lead) {
            leadWidth = std::max(leadWidth, widthWith(*f, leadText, leadValue));
            leadGap = std::max(leadGap, before(*f));
        }
        const int leadTotal = lead.empty() ? 0 : leadWidth + leadGap;
        int labelW = 0;
        for (int line = 0; line < 2; ++line)
            if (labels[line]) labelW = std::max(labelW, labelWidth(p, t, labels[line]->text.str(), footRole));
        const int labelCol = labelW ? labelW + labelGap : 0;
        // The free items that fit; the first ones of a line give way (a "..." takes their place).
        size_t skip[2] = {0, 0};
        auto freeWidth = [&](int line) {
            int w = 0;
            for (size_t i = skip[line]; i < items[line].size(); ++i) w += itemWidth(*items[line][i]) + (i > skip[line] ? before(*items[line][i]) : 0);
            if (skip[line] > 0) w += labelWidth(p, t, "...", footRole) + gap;
            return w;
        };
        for (int line = 0; line < 2; ++line)
            while (skip[line] + 1 < items[line].size() && leadTotal + labelCol + freeWidth(line) > maxWidth) ++skip[line];
        const int blockW = leadTotal + labelCol + std::max(freeWidth(0), freeWidth(1));
        const int blockX = W - marginX - blockW;
        footerStart = blockX;
        // One item at x on the row at y: the symbol, the text, the bar, the value. Returns the x after it.
        auto drawItem = [&](const FooterTextSpec &f, int x, int y, int textW, int valueW) {
            const Color c = f.tone == Tone::Neutral ? t.text(f.tier) : t.tone(f.tone);
            if (f.icon != IconId::None) {
                drawIcon(p, f.icon, {x, y + (rowH - iconSize) / 2, iconSize, iconSize}, c, std::max(2, t.px(2)));
                x += iconSize + iconGap;
            }
            drawLabelColor(p, t, {x, y, textW, rowH}, f.text.str(), footRole, c, Align::Left);
            x += textW;
            if (f.bar >= 0.0f) {
                x += partGap;
                const Rect track{x, y + (rowH - barH) / 2, barW, barH};
                p.fillRoundedRect(track, barH / 2, t.text(TextTier::Muted).withAlpha(70));
                const int fill = std::max(f.bar > 0.0f ? barH : 0, int(f.bar * float(barW) + 0.5f));
                if (fill > 0) p.fillRoundedRect({track.x, track.y, std::min(barW, fill), barH}, barH / 2, f.tone == Tone::Neutral ? t.palette.topBarFocus : c);
                x += barW;
            }
            if (!f.value.empty()) {
                x += partGap;
                drawLabelColor(p, t, {x, y, valueW, rowH}, f.value.str(), footRole, c, Align::Left);
                x += valueW;
            }
            return x;
        };
        for (int line = 0; line < 2; ++line) {
            const int y = blockTop + line * rowH;
            for (const FooterTextSpec *f : lead)
                if ((f->line == 1 ? 1 : 0) == line) drawItem(*f, blockX, y, leadText, leadValue);
            const int rowX = blockX + leadTotal;
            if (labels[line])
                drawLabelColor(p, t, {rowX, y, labelW, rowH}, labels[line]->text.str(), footRole, t.text(TextTier::Muted), Align::Left);
            int x = rowX + labelCol;
            if (skip[line] > 0) {
                const int w = labelWidth(p, t, "...", footRole);
                drawLabelColor(p, t, {x, y, w, rowH}, "...", footRole, t.text(TextTier::Muted), Align::Left);
                x += w + gap;
            }
            for (size_t i = skip[line]; i < items[line].size(); ++i) {
                const FooterTextSpec &f = *items[line][i];
                if (f.atEnd) { drawItem(f, blockX + blockW - itemWidth(f), y, textWidth(f), valueWidth(f)); continue; }
                if (i > skip[line]) x += before(f);
                x = drawItem(f, x, y, textWidth(f), valueWidth(f));
            }
        }
    }
    const int helpW = std::max(0, footerStart - gap - marginX);
    if (spec.hold.active)
        drawHoldProgress(p, t, {marginX, barTop, helpW, t.bottomBarHeight()}, spec.hold.hint, spec.hold.progress);
    else
        drawHints(p, t, {marginX, barTop, helpW, t.bottomBarHeight()}, spec.help);
}

Rect drawShell(Painter &p, const Theme &t, const ShellSpec &spec) {
    const Rect all = p.bounds();
    const int W = all.w, H = all.h;
    const int marginX = t.marginX();

    drawPage(p, t, all);
    // The top bar fades into the page below its items.
    if (t.palette.topBarSolid) {
        // Light mode: solid up to the bar (nav items and tabs are light text on it), then a short fade.
        p.fillRect({0, 0, W, t.topBarHeight() - t.px(8)}, t.palette.topBarFill.withAlpha(238));
        p.fillGradient({0, t.topBarHeight() - t.px(8), W, t.px(8) + t.px(24)}, t.palette.topBarFill.withAlpha(238),
                       t.palette.topBarFill.withAlpha(0));
    } else {
        p.fillGradient({0, 0, W, t.topBarHeight()}, t.palette.topBarFill.withAlpha(210), t.palette.background.withAlpha(0));
    }

    // ---- nav items and tabs. Order of giving way when the bar is too narrow: nav items drop first
    //      (lowest priority first), then the tabs fall back to icons, then labels are elided.
    struct Placed { const NavItemSpec *item; int width; bool left; bool kept; };
    std::vector<Placed> placed;
    for (const NavItemSpec &item : spec.left) placed.push_back({&item, navItemWidth(p, t, item), true, true});
    for (const NavItemSpec &item : spec.right) placed.push_back({&item, navItemWidth(p, t, item), false, true});

    const int navGap = t.px(40);
    const int clearance = t.px(24);
    auto sideWidth = [&](bool left) {
        int total = 0, count = 0;
        for (const Placed &pl : placed)
            if (pl.kept && pl.left == left) { total += pl.width; ++count; }
        return count ? total + (count - 1) * navGap : 0;
    };

    const int tabSize = t.size(TextRole::Tab);
    const int n = int(spec.tabs.size());
    const int iconSize = spec.tabIconPx > 0 ? spec.tabIconPx : t.px(26), iconGap = t.px(10);
    auto hasIcon = [&](int i) { return bool(spec.tabs[i].icon); };
    bool allIcons = n > 0;
    for (int i = 0; i < n; ++i) allIcons = allIcons && hasIcon(i);

    TabDisplay mode = spec.tabDisplay;
    if (mode != TabDisplay::Names && !allIcons) mode = TabDisplay::Names;   // no pictures: names

    // The lead tab (far left, apart from the row): its width in the current display mode.
    auto leadWidth = [&]() {
        if (!spec.hasLeadTab) return 0;
        const bool icon = bool(spec.leadTab.icon) || (spec.leadTab.picture && spec.leadTab.picture->valid());   // the lead tab always shows its picture (the person) and the name, whatever the row shows
        // A long name is elided: the lead tab never takes more than this from the row.
        if (spec.leadIconOnly && icon) return iconSize;
        const int label = std::min(t.px(300), p.measure(spec.leadActive ? FontRole::Bold : FontRole::Regular, tabSize, spec.leadTab.label.str()));
        return (icon ? iconSize + iconGap : 0) + label;
    };

    // The width of each tab for a display mode (the active tab is bold, hence wider).
    auto tabWidths = [&](TabDisplay mode) {
        std::vector<int> w;
        for (int i = 0; i < n; ++i) {
            const bool active = i == spec.activeTab;
            const int label = p.measure(active ? FontRole::Bold : FontRole::Regular, tabSize, spec.tabs[i].label.str());
            const bool icon = hasIcon(i) && mode != TabDisplay::Names;
            if (mode == TabDisplay::Icons && icon) w.push_back(iconSize);
            else w.push_back((icon ? iconSize + iconGap : 0) + label);
        }
        return w;
    };
    auto spacingFor = [&](TabDisplay mode) { return t.px(mode == TabDisplay::Icons ? 54 : 44); };
    const int minSpacing = t.px(16);
    auto minTotal = [&](const std::vector<int> &w) {
        int total = 0;
        for (size_t i = 0; i < w.size(); ++i) total += w[i] + (i ? minSpacing : 0);
        return total;
    };
    auto available = [&]() {
        const int l = sideWidth(true), r = sideWidth(false);
        const int lead = leadWidth();
        int from = l ? marginX + l + clearance : marginX;
        if (lead) from = std::max(from, marginX + lead + clearance);
        const int to = r ? W - marginX - r - clearance : W - marginX;
        return to - from;
    };

    std::vector<int> widths = tabWidths(mode);
    while (n > 0 && minTotal(widths) > available()) {
        int victim = -1;
        for (size_t i = 0; i < placed.size(); ++i)
            if (placed[i].kept && (victim < 0 || placed[i].item->priority < placed[victim].item->priority)) victim = int(i);
        if (victim >= 0) { placed[victim].kept = false; continue; }
        if (mode != TabDisplay::Icons && allIcons) { mode = TabDisplay::Icons; widths = tabWidths(mode); continue; }
        break;
    }

    int leftX = marginX;
    int rightX = W - marginX;
    // Compact: single-line items (clock, status) share the centre line of the tab row.
    auto navY = [&](const NavItemSpec &it, int normal) {
        if (!t.compact() || !it.rows.empty() || !it.secondary.empty()) return normal;
        const bool bold = it.isClock;
        const int line = p.lineHeight(bold ? FontRole::Bold : FontRole::Regular, t.size(it.isClock ? TextRole::Clock : TextRole::Body));
        return t.topBarHeight() / 2 - t.px(4) - line / 2;
    };
    for (const Placed &pl : placed) {
        if (!pl.kept || !pl.left) continue;
        drawNavItem(p, t, leftX, navY(*pl.item, t.px(16)), pl.width, *pl.item, Align::Left);
        leftX += pl.width + navGap;
    }
    for (size_t i = placed.size(); i-- > 0;) {
        const Placed &pl = placed[i];
        if (!pl.kept || pl.left) continue;
        drawNavItem(p, t, rightX - pl.width, navY(*pl.item, t.px(18)), pl.width, *pl.item, Align::Right);
        rightX -= pl.width + navGap;
    }

    // ---- tabs: centered on the canvas when there is room, otherwise between the nav areas;
    //      spacing shrinks first, then labels are elided
    if (n > 0) {
        const int l = sideWidth(true), r = sideWidth(false);
        int availLeft = l ? marginX + l + clearance : marginX;
        if (spec.hasLeadTab) availLeft = std::max(availLeft, marginX + leadWidth() + clearance);
        const int availRight = r ? W - marginX - r - clearance : W - marginX;
        const int room = availRight - availLeft;
        int widthsTotal = 0;
        for (int w : widths) widthsTotal += w;
        int spacing = spacingFor(mode);
        std::vector<int> drawW = widths;
        if (widthsTotal + spacing * (n - 1) > room) spacing = std::max(minSpacing, n > 1 ? (room - widthsTotal) / (n - 1) : 0);
        if (widthsTotal + spacing * (n - 1) > room) {
            const int share = std::max(t.px(40), (room - spacing * (n - 1)) / n);
            for (int i = 0; i < n; ++i) drawW[i] = std::min(widths[i], share);
        }
        int total = 0;
        for (int i = 0; i < n; ++i) total += drawW[i] + (i ? spacing : 0);
        int x = (W - total) / 2;
        if (x < availLeft || x + total > availRight) x = std::max(availLeft, (availLeft + availRight - total) / 2);
        if (t.compact() && total <= room) x = availRight - total;   // compact: the tabs stand at the right edge, the clock is in the footer
        const int textH = p.lineHeight(FontRole::Bold, tabSize);
        const int lineH = spec.tabIconPx > 0 ? std::max(textH, iconSize) : textH;   // compact: the icon sets the height of the row
        const int y = (t.topBarHeight() - lineH) / 2 - t.px(4);
        for (int i = 0; i < n; ++i) {
            const bool active = i == spec.activeTab;
            const FontRole role = active ? FontRole::Bold : FontRole::Regular;
            Color c = active ? t.palette.topBarText : t.palette.topBarMuted;
            if (spec.tabsLocked) c = c.withAlpha(140);
            const bool icon = hasIcon(i) && mode != TabDisplay::Names;
            int textX = x;
            if (icon) {
                spec.tabs[i].icon->draw(p, x, y + (lineH - spec.tabs[i].icon->height()) / 2, c);
                textX += iconSize + iconGap;
            }
            if (mode != TabDisplay::Icons || !icon)
                p.drawText(role, tabSize, textX, y,
                           p.elide(role, tabSize, spec.tabs[i].label.str(), std::max(0, drawW[i] - (textX - x))), c);
            if (active && t.headingShare() >= 100) {   // 240p: no underline
                const int uh = std::max(2, t.px(3));
                p.fillRoundedRect({x, y + lineH + t.px(4), drawW[i], uh}, uh / 2,
                                  spec.tabsLocked ? t.palette.topBarFocus.withAlpha(140) : t.palette.topBarFocus);
            }
            x += drawW[i] + spacing;
        }
    }

    // ---- the lead tab: far left, on the line of the row
    if (spec.hasLeadTab) {
        const int textH = p.lineHeight(FontRole::Bold, tabSize);
        const int lineH = spec.tabIconPx > 0 ? std::max(textH, iconSize) : textH;
        const int y = (t.topBarHeight() - lineH) / 2 - t.px(4);
        const bool active = spec.leadActive;
        const FontRole role = active ? FontRole::Bold : FontRole::Regular;
        Color c = active ? t.palette.topBarText : t.palette.topBarMuted;
        if (spec.tabsLocked) c = c.withAlpha(140);
        const bool picture = spec.leadTab.picture && spec.leadTab.picture->valid();
        const bool icon = picture || bool(spec.leadTab.icon);
        const int w = leadWidth();
        int textX = marginX;
        if (picture) {
            p.drawImage(*spec.leadTab.picture, {marginX, y + (lineH - iconSize) / 2, iconSize, iconSize}, spec.tabsLocked ? 140 : 255, iconSize / 2);
            textX += iconSize + iconGap;
        } else if (icon) {
            spec.leadTab.icon->draw(p, marginX, y + (lineH - spec.leadTab.icon->height()) / 2, c);
            textX += iconSize + iconGap;
        }
        if (!(spec.leadIconOnly && icon))
            p.drawText(role, tabSize, textX, y, p.elide(role, tabSize, spec.leadTab.label.str(), std::max(0, w - (textX - marginX))), c);
        if (active && t.headingShare() >= 100) {
            const int uh = std::max(2, t.px(3));
            p.fillRoundedRect({marginX, y + lineH + t.px(4), w, uh}, uh / 2,
                              spec.tabsLocked ? t.palette.topBarFocus.withAlpha(140) : t.palette.topBarFocus);
        }
    }

    drawShellBottomBar(p, t, spec);

    const int barTop = H - t.bottomBarHeight();
    // ---- the content window
    const int top = t.topBarHeight() + t.marginY();
    return {marginX, top, W - 2 * marginX, barTop - top - t.marginY()};
}

void drawSplash(Painter &p, const Theme &t, const Image *logo, float fraction, const std::string &status) {
    const Rect all = p.bounds();
    p.clear(t.palette.background);
    // Full HD: sizes in design pixels. The compact display (CRT) shrinks design pixels, which left the logo and the bar tiny:
    // there they follow the screen (logo 40 % of the height, bar 60 % of the width, a bar as thick as a row needs).
    // (The host's start splash has a theme that is not marked compact, so the screen's height decides: 600 lines or less.)
    const bool compact = t.compact() || all.h <= 600;
    const int logoSize = compact ? std::min(all.h * 40 / 100, all.w / 3) : t.px(128);
    const Rect logoArea{(all.w - logoSize) / 2, (all.h - logoSize) / 2 - t.px(30), logoSize, logoSize};
    if (logo && logo->valid()) p.drawImage(*logo, logoArea, 255, t.px(16));
    const int barW = compact ? all.w * 60 / 100 : t.px(280);
    const Rect bar{all.w / 2 - barW / 2, logoArea.bottom() + (compact ? all.h / 14 : t.px(40)), barW, compact ? std::max(12, all.h / 32) : t.px(12)};
    drawProgressBar(p, t, bar, fraction, false);
    if (!status.empty()) {
        const int line = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
        drawLabel(p, t, {all.w / 2 - t.px(400), bar.bottom() + t.px(16), t.px(800), line}, status, TextRole::Body,
                  TextTier::Muted, Align::Center);
    }
}

}  // namespace ui
