#pragma once

#include <algorithm>
#include <memory>

#include "Image.h"
#include "ui-framework/core/Image.h"

// Copies a decoded device image (the cover pipeline's Image) into the framework's image type.
inline ui::ImagePtr toUiImage(const Image &image) {
    ui::ImagePtr out = std::make_shared<ui::Image>(image.width(), image.height());
    for (int y = 0; y < image.height(); ++y) std::copy(image.row(y), image.row(y) + image.width(), out->row(y));
    out->setOpaque(image.opaque());
    return out;
}
