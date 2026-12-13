#pragma once

#include <cstdint>
#include <linux/fb.h>
#include <string>
#include <vector>

#include "ui-framework/core/Geometry.h"
#include "ui-framework/render/soft/Canvas.h"

// Owns the mapped framebuffer and pushes a finished canvas (the framework's software canvas) to it.
class Framebuffer {
public:
    ~Framebuffer();

    bool open(const std::string &device = "/dev/fb0");
    void close();

    // A size the GUI draws for instead of the framebuffer's own (screenshots of a CRT's screen on a Full HD device): nothing is then
    // copied to the framebuffer, the television is left alone.
    void setVirtualSize(int width, int height) { virtualWidth_ = width; virtualHeight_ = height; }
    int width() const { return virtualWidth_ > 0 ? virtualWidth_ : int(var_.xres); }
    int height() const { return virtualHeight_ > 0 ? virtualHeight_ : int(var_.yres); }
    int bitsPerPixel() const { return int(var_.bits_per_pixel); }
    std::string describe() const;

    void present(const ui::Canvas &canvas);

    // Pushes only the listed regions. A full 1080p frame costs ~14 ms of pure
    // memory traffic, so transferring just what changed is the largest single win.
    void present(const ui::Canvas &canvas, const std::vector<ui::Rect> &regions);

private:
    int fd_ = -1;
    uint8_t *memory_ = nullptr;
    size_t size_ = 0;
    bool directCopy_ = false;
    int virtualWidth_ = 0, virtualHeight_ = 0;
    fb_var_screeninfo var_{};
    fb_fix_screeninfo fix_{};
};
