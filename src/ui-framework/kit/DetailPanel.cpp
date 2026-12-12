#include "ui-framework/kit/DetailPanel.h"

#include <algorithm>

#include "ui-framework/kit/Grid.h"

namespace ui {

GridListRects splitGridList(const Theme &t, const Rect &area) {
    const int gap = t.gap();
    const int half = (area.w - gap) / 2;
    return {{area.x, area.y, half, area.h}, {area.x + half + gap, area.y, area.w - half - gap, area.h}};
}

namespace {

Rect detailPictureRect(const Rect &slot, const ImagePtr &art) {
    if (!art || !art->valid()) return Rect{};
    return Rect{slot.x + (slot.w - art->width()) / 2, slot.y + (slot.h - art->height()) / 2, art->width(), art->height()};
}

// The picture: its own size, centered in the slot, clipped to it. It is never scaled.
void drawDetailPicture(Painter &p, const Theme &t, const Rect &slot, const ImagePtr &art, bool square) {
    p.pushClip(slot);
    if (art && art->valid()) p.drawImage(*art, detailPictureRect(slot, art), 255, square ? 0 : t.px(Radius::chip));
    else drawCoverPlaceholder(p, t, slot, false);
    p.popClip();
}

}  // namespace

Rect detailPanelSlot(Painter &p, const Theme &t, const Rect &area, bool hasStatus) {
    const Rect inner = area.inset(t.px(24));
    const int titleH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    const int subH = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    const int statusH = hasStatus ? p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(12) : 0;
    const int captionH = titleH + t.px(4) + subH + statusH;
    return Rect{inner.x, inner.y, inner.w, std::max(0, inner.h - captionH - t.px(Space::titleGap))};
}

void drawDetailPanel(Painter &p, const Theme &t, const Rect &area, const DetailSpec &spec) {
    drawSurface(p, t, area, SurfaceRole::Faint, t.px(Radius::panel));
    for (const DetailSpec::Backdrop &b : spec.backdrops) {   // cover the panel, cropped by the clip; faint, so the text and the cover stay in front
        if (!b.image || !b.image->valid() || b.level == 0) continue;
        const long iw = b.image->width(), ih = b.image->height();
        const bool wider = iw * area.h > ih * area.w;   // the picture is wider than the panel: it fills the height, the sides are cropped
        const int w = wider ? int(iw * area.h / ih) : area.w;
        const int h = wider ? area.h : int(ih * area.w / iw);
        p.pushClip(area);
        p.drawImage(*b.image, {area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h}, uint8_t(int(b.level) * 44 / 255), 0);
        p.popClip();
    }
    const int pad = t.px(24);
    const Rect inner = area.inset(pad);

    // Caption block at the bottom: title, muted subtitle, optional status.
    const int titleH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    const int subH = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
    const Rect slot = detailPanelSlot(p, t, area, !spec.status.empty());
    drawDetailPicture(p, t, slot, spec.art, spec.artSquare);

    int y = slot.bottom() + t.px(Space::titleGap);
    drawLabel(p, t, {inner.x, y, inner.w, titleH}, spec.title.str(), TextRole::Heading, TextTier::Primary, Align::Left, true);
    y += titleH + t.px(4);
    bool tailDrawn = false;
    if (!spec.subtitleTail.empty()) {
        const std::string head = spec.subtitle.str().empty() ? std::string() : spec.subtitle.str() + Catalog::get().tr("format.parts");
        const int icon = std::max(8, subH * 3 / 4), gap = t.px(6);
        const std::string tail = spec.subtitleTail.str();
        const int headW = labelWidth(p, t, head, TextRole::Body);
        const int tailW = labelWidth(p, t, tail, TextRole::Body);
        const bool hasIcon = spec.subtitleTailIcon != IconId::None;
        const int used = headW + (hasIcon ? icon + gap : 0) + tailW;
        if (used <= inner.w) {
            int x = inner.x;
            drawLabel(p, t, {x, y, headW + t.px(4), subH}, head, TextRole::Body, TextTier::Muted);
            x += headW;
            if (hasIcon) {
                drawIcon(p, spec.subtitleTailIcon, {x, y + (subH - icon) / 2, icon, icon}, t.text(TextTier::Muted), std::max(2, t.px(2)));
                x += icon + gap;
            }
            drawLabel(p, t, {x, y, tailW + t.px(4), subH}, tail, TextRole::Body, TextTier::Muted);
            tailDrawn = true;
        }
    }
    if (!tailDrawn) drawLabel(p, t, {inner.x, y, inner.w, subH}, spec.subtitle.str(), TextRole::Body, TextTier::Muted);
    if (!spec.status.empty()) {
        y += subH + t.px(12);
        drawStatus(p, t, inner.x, y, spec.statusTone, spec.status.str(), TextRole::Body);
    }
}

}  // namespace ui
