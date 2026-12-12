#pragma once

#include "ui-framework/kit/Components.h"

namespace ui {

// ---- DetailPanel: the detail of the focused entry (docs/components/DetailPanel.md): a picture at its
//      native size (never scaled, no shadow), the title and a muted second line, and an optional status.
struct DetailSpec {
    // Optional pictures behind everything, covering the panel, drawn very faint (a game's own backdrop). Two, so the caller can cross-fade: each
    // has its own level, 0..255 of the faintest opacity the panel allows (255 = the full faint look, 0 = not drawn).
    struct Backdrop { ImagePtr image; uint8_t level = 0; };
    Backdrop backdrops[2];
    ImagePtr art;               // the prepared picture; drawn centered at its own size
    bool artSquare = false;     // drawn with square corners: for a moving picture (video), so that repainting
                                // it alone over its last frame gives exactly what a full draw gives
    Text title, subtitle;
    // An optional short value at the end of the subtitle line, behind a small icon (a rating: a star and "4.7"). It is left out when it would not fit.
    Text subtitleTail;
    IconId subtitleTailIcon = IconId::None;
    Text status;                // optional status word under the caption
    Tone statusTone = Tone::Neutral;
};

void drawDetailPanel(Painter &p, const Theme &t, const Rect &area, const DetailSpec &spec);
// The picture slot drawDetailPanel() uses inside `area` (the picture is centered in it at its own size).
// Lets a caller that repaints the picture alone know where it sits.
Rect detailPanelSlot(Painter &p, const Theme &t, const Rect &area, bool hasStatus);

// ---- Grid-List, the third grid view (after Grid and Grid-Small): a list of entries on the left and the
//      detail of the focused entry on the right, a gap between them.
struct GridListRects { Rect list, detail; };
GridListRects splitGridList(const Theme &t, const Rect &area);

}  // namespace ui
