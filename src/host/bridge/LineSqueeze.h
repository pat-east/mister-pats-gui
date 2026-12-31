#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "ui-framework/render/soft/Canvas.h"

// A 15 kHz screen has 240 lines. The GUI is drawn for twice that many and squeezed afterwards, inside a safe area (a CRT hides
// some of its edges). Sizes are in lines of the 480 line picture and in pixels.
namespace lines240 {

// The picture sits a little high on the CRTs it was tried on: the top keeps 28 lines, the bottom only 8 (of the 480), so the content uses the room down there.
constexpr int kSafeX = 24, kSafeTop = 28, kSafeBottom = 8, kSafeY = kSafeTop + kSafeBottom;   // kSafeY: both together
constexpr int kFontFactor = 190;            // the type, in percent of the Full HD size: half the lines show it half as high, so it is larger than on 480 lines
constexpr int kMaxFramebufferLines = 300;   // a framebuffer of this many lines or fewer is such a screen

// The part `logical` of `src` (twice the lines of `dst`, less the safe area) squeezed into `dst`: every two lines become one. Light on dark
// (the text) keeps its strength: the brighter of the two lines counts three times, the other once. Returns the changed rectangle of `dst`.
inline ui::Rect squeeze(const ui::Canvas &src, ui::Canvas &dst, const ui::Rect &logical, std::vector<uint32_t> &buffer) {
    const ui::Rect r = logical.intersect(src.bounds());
    const int y0 = r.y / 2, y1 = (r.bottom() + 1) / 2;
    const int w = r.w, h = y1 - y0;
    if (w <= 0 || h <= 0) return ui::Rect{0, 0, 0, 0};
    buffer.resize(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const uint8_t *a = reinterpret_cast<const uint8_t *>(src.row((y0 + y) * 2) + r.x);
        const uint8_t *b = reinterpret_cast<const uint8_t *>(src.row((y0 + y) * 2 + 1) + r.x);
        uint8_t *d = reinterpret_cast<uint8_t *>(&buffer[size_t(y) * w]);
        for (int i = 0; i < w * 4; ++i) {
            const int hi = std::max(a[i], b[i]), lo = std::min(a[i], b[i]);
            d[i] = uint8_t((hi * 3 + lo) / 4);
        }
    }
    const int x = r.x + kSafeX, y = y0 + kSafeTop / 2;
    dst.blit(buffer.data(), w, h, x, y);
    return ui::Rect{x, y, w, h};
}

}  // namespace lines240
