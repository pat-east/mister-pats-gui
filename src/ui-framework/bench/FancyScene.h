// The Fancy Screensaver scene of the rendering benchmark (docs/GPU.md, "Proof of concept").
//
// A pure animation model plus a draw function that talks only to ui::Painter. It is built to be the worst case
// for a CPU renderer and the best fit for a hardware one: the whole screen changes every frame (nothing is left
// to dirty rectangles), covers are drawn scaled with changing alpha and overlap each other, and hundreds of small
// translucent sprites move over and under them.
//
// Fair comparison between renderers:
//  - The scene advances by a fixed time step per frame from a fixed seed, so every renderer sees the same sequence
//    of states. Only how long each frame takes differs.
//  - The random numbers come from a small generator of our own, not from <random>, whose distributions differ
//    between standard libraries.
//  - draw() is const and uses nothing but the Painter interface.
#pragma once

#include <cstdint>
#include <vector>

#include "ui-framework/core/Image.h"
#include "ui-framework/core/Painter.h"

namespace ui {
namespace bench {

// Small, portable, deterministic generator (xorshift32). Same sequence on every platform.
class Rng {
public:
    explicit Rng(uint32_t seed = 1) : s_(seed ? seed : 1) {}
    uint32_t next() {
        s_ ^= s_ << 13;
        s_ ^= s_ >> 17;
        s_ ^= s_ << 5;
        return s_;
    }
    // [0, 1)
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
    int below(int n) { return n > 0 ? int(next() % uint32_t(n)) : 0; }

private:
    uint32_t s_;
};

// What a step of the load scenario asks for.
struct Load {
    int particles = 0;
    int covers = 0;
    int glows = 0;   // large soft light blobs behind the covers (the big alpha quads)
};

// The images the scene draws. Built once, shared by every renderer.
struct SceneAssets {
    std::vector<ImagePtr> covers;      // opaque box art, any size (drawn scaled)
    std::vector<ImagePtr> sprites;     // soft round sprites, ARGB with alpha, drawn unscaled
    ImagePtr glow;                     // one large soft round blob, ARGB with alpha, drawn scaled
};

// Procedural assets, identical on every run and machine: `coverCount` opaque covers of coverSize x coverSize
// (gradients with a pattern, so scaling errors are visible), sprites in three sizes and three tints, one glow.
SceneAssets makeAssets(int coverCount, int coverSize);

class FancyScene {
public:
    static constexpr int kMaxParticles = 2000;
    static constexpr int kMaxCovers = 24;
    static constexpr int kMaxGlows = 4;
    static constexpr float kStep = 1.0f / 60.0f;   // seconds of scene time per frame

    FancyScene(int width, int height, const SceneAssets &assets, uint32_t seed = 12345);

    // Takes effect at once: new particles and covers start fresh, removed ones vanish.
    void setLoad(const Load &load);
    const Load &load() const { return load_; }

    // Advances the scene by one fixed step.
    void step();

    // Draws the whole scene, background included, at full resolution.
    void draw(Painter &painter) const;

    long frame() const { return frame_; }

private:
    struct Particle {
        float x = 0, y = 0, vx = 0, vy = 0;
        float age = 0, life = 1;
        int sprite = 0;
        float alpha = 1;
        bool front = false;   // drawn over the covers instead of under them
    };
    struct CoverSlot {
        float x = 0, y = 0, vx = 0, vy = 0;
        float age = 0, life = 1;
        float size = 0;       // base edge length in pixels
        int image = 0;
    };
    struct Glow {
        float phase = 0, speed = 0, radius = 0, ax = 0, ay = 0, cx = 0, cy = 0;
        float alpha = 0;
    };

    void spawnParticle(Particle &p, bool initial);
    void spawnCover(CoverSlot &c, bool initial);
    static float smooth(float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t); }

    int width_, height_;
    const SceneAssets &assets_;
    Rng rng_;
    Load load_;
    long frame_ = 0;
    std::vector<Particle> particles_;
    std::vector<CoverSlot> covers_;
    std::vector<Glow> glows_;
    int nextImage_ = 0;
};

// The scenario of the benchmark: steps that raise the load, so the point where a renderer gives out shows.
struct Step {
    Load load;
    float seconds;     // scene time the step lasts (60 frames per second of scene time)
    const char *label;
};
std::vector<Step> defaultSteps();

}  // namespace bench
}  // namespace ui
