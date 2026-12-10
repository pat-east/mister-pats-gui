#include "ui-framework/bench/FancyScene.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace bench {

namespace {

// A wave in [-1, 1] with period 1, softened like a sine without calling libm (the same on every platform).
float wave(float p) {
    const float f = p - std::floor(p);
    const float tri = 4.0f * std::fabs(f - 0.5f) - 1.0f;
    return tri * (1.5f - 0.5f * tri * tri);
}

// Fade in over `fade` seconds at the start of a life and out over `fade` seconds at its end.
float edge(float age, float life, float fade) {
    const float a = std::min(1.0f, std::max(0.0f, age / fade));
    const float b = std::min(1.0f, std::max(0.0f, (life - age) / fade));
    const float m = std::min(a, b);
    return m * m * (3 - 2 * m);
}

constexpr int kSpriteSizes[3] = {12, 20, 32};

uint32_t packArgb(int a, int r, int g, int b) {
    return (uint32_t(a & 255) << 24) | (uint32_t(r & 255) << 16) | (uint32_t(g & 255) << 8) | uint32_t(b & 255);
}

ImagePtr makeCover(int index, int size) {
    auto img = std::make_shared<Image>(size, size);
    img->setOpaque(true);
    const int r0 = 40 + (index * 53) % 150, g0 = 40 + (index * 97) % 150, b0 = 60 + (index * 29) % 150;
    const int border = std::max(2, size / 60);
    for (int y = 0; y < size; ++y) {
        uint32_t *row = img->row(y);
        for (int x = 0; x < size; ++x) {
            int r = r0 + x * 60 / size, g = g0 + y * 60 / size, b = b0 + (((x / 16) ^ (y / 16)) & 1) * 24;
            const int dx = std::abs(x - size / 2), dy = std::abs(y - size / 2);
            if (dx + dy < size / 4) { r += 50; g += 50; b += 50; }                       // a diamond: scaling errors show
            if (x < border || y < border || x >= size - border || y >= size - border) { r /= 3; g /= 3; b /= 3; }
            row[x] = packArgb(255, std::min(255, r), std::min(255, g), std::min(255, b));
        }
    }
    return img;
}

ImagePtr makeSoftBlob(int size, int r, int g, int b, int peakAlpha) {
    auto img = std::make_shared<Image>(size, size);
    const float c = (size - 1) * 0.5f, radius = size * 0.5f;
    for (int y = 0; y < size; ++y) {
        uint32_t *row = img->row(y);
        for (int x = 0; x < size; ++x) {
            const float d = std::sqrt((x - c) * (x - c) + (y - c) * (y - c)) / radius;
            const float f = d >= 1.0f ? 0.0f : (1.0f - d) * (1.0f - d);
            row[x] = packArgb(int(peakAlpha * f), r, g, b);
        }
    }
    return img;
}

}  // namespace

SceneAssets makeAssets(int coverCount, int coverSize) {
    SceneAssets a;
    for (int i = 0; i < coverCount; ++i) a.covers.push_back(makeCover(i, coverSize));
    static const int tints[3][3] = {{255, 214, 150}, {150, 200, 255}, {255, 255, 255}};
    for (int s = 0; s < 3; ++s)
        for (int t = 0; t < 3; ++t) a.sprites.push_back(makeSoftBlob(kSpriteSizes[s], tints[t][0], tints[t][1], tints[t][2], 255));
    a.glow = makeSoftBlob(256, 60, 110, 220, 150);
    return a;
}

FancyScene::FancyScene(int width, int height, const SceneAssets &assets, uint32_t seed)
    : width_(width), height_(height), assets_(assets), rng_(seed) {}

void FancyScene::spawnParticle(Particle &p, bool initial) {
    const float k = height_ / 1080.0f;
    p.life = rng_.range(3.0f, 8.0f);
    p.age = initial ? rng_.range(0.0f, p.life) : 0.0f;
    p.x = rng_.range(0.0f, float(width_));
    p.y = initial ? rng_.range(0.0f, float(height_)) : rng_.range(0.0f, float(height_));
    p.vx = rng_.range(-30.0f, 30.0f) * k;
    p.vy = rng_.range(-60.0f, -10.0f) * k;
    p.sprite = rng_.below(int(assets_.sprites.size()));
    p.alpha = rng_.range(0.35f, 0.9f);
    p.front = (rng_.next() & 1) != 0;
}

void FancyScene::spawnCover(CoverSlot &c, bool initial) {
    const float k = height_ / 1080.0f;
    c.size = 0.27f * height_ * rng_.range(0.8f, 1.15f);
    c.life = rng_.range(5.0f, 9.0f);
    c.age = initial ? rng_.range(0.0f, c.life) : 0.0f;
    c.x = rng_.range(0.15f, 0.85f) * width_;
    c.y = rng_.range(0.2f, 0.8f) * height_;
    c.vx = rng_.range(-40.0f, 40.0f) * k;
    c.vy = rng_.range(-25.0f, 25.0f) * k;
    c.image = assets_.covers.empty() ? 0 : (nextImage_++ % int(assets_.covers.size()));
}

void FancyScene::setLoad(const Load &load) {
    load_.particles = std::max(0, std::min(kMaxParticles, load.particles));
    load_.covers = std::max(0, std::min(kMaxCovers, load.covers));
    load_.glows = std::max(0, std::min(kMaxGlows, load.glows));
    const size_t np = size_t(load_.particles), nc = size_t(load_.covers), ng = size_t(load_.glows);
    const size_t oldP = particles_.size(), oldC = covers_.size(), oldG = glows_.size();
    particles_.resize(np);
    covers_.resize(nc);
    glows_.resize(ng);
    for (size_t i = oldP; i < np; ++i) spawnParticle(particles_[i], true);
    for (size_t i = oldC; i < nc; ++i) spawnCover(covers_[i], true);
    for (size_t i = oldG; i < ng; ++i) {
        Glow &g = glows_[i];
        g.phase = rng_.unit();
        g.speed = rng_.range(0.03f, 0.08f);
        g.radius = 0.38f * height_ * rng_.range(0.8f, 1.2f);
        g.cx = rng_.range(0.2f, 0.8f) * width_;
        g.cy = rng_.range(0.25f, 0.75f) * height_;
        g.ax = 0.15f * width_;
        g.ay = 0.12f * height_;
        g.alpha = rng_.range(0.5f, 0.9f);
    }
}

void FancyScene::step() {
    const float dt = kStep;
    ++frame_;
    for (Particle &p : particles_) {
        p.age += dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.age >= p.life || p.y < -40 || p.x < -40 || p.x > width_ + 40) spawnParticle(p, false);
    }
    for (CoverSlot &c : covers_) {
        c.age += dt;
        c.x += c.vx * dt;
        c.y += c.vy * dt;
        if (c.age >= c.life) spawnCover(c, false);
    }
    for (Glow &g : glows_) g.phase += g.speed * dt;
}

void FancyScene::draw(Painter &painter) const {
    // Background: a vertical gradient whose colors drift slowly, redrawn completely every frame on purpose.
    const float t = frame_ * kStep;
    const float w = 0.5f + 0.5f * wave(t / 20.0f);
    painter.fillGradient(painter.bounds(),
                         Color::lerp(Color::rgb(0x0E1222), Color::rgb(0x18102C), w),
                         Color::lerp(Color::rgb(0x060810), Color::rgb(0x0A1424), w));

    if (assets_.glow) {
        for (const Glow &g : glows_) {
            const float cx = g.cx + g.ax * wave(g.phase), cy = g.cy + g.ay * wave(g.phase * 0.7f + 0.25f);
            const int r = int(g.radius);
            const float pulse = 0.65f + 0.35f * wave(g.phase * 1.3f);
            painter.drawImage(*assets_.glow, Rect{int(cx) - r, int(cy) - r, 2 * r, 2 * r}, uint8_t(255.0f * g.alpha * pulse), 0);
        }
    }

    auto drawParticles = [&](bool front) {
        for (const Particle &p : particles_) {
            if (p.front != front) continue;
            const Image &s = *assets_.sprites[size_t(p.sprite)];
            const float a = p.alpha * edge(p.age, p.life, 1.0f);
            if (a <= 0.01f) continue;
            painter.drawImage(s, Rect{int(p.x) - s.width() / 2, int(p.y) - s.height() / 2, s.width(), s.height()}, uint8_t(255.0f * a), 0);
        }
    };
    drawParticles(false);

    for (const CoverSlot &c : covers_) {
        if (assets_.covers.empty()) break;
        const float grow = 0.6f + 0.5f * smooth(c.age / c.life);   // 60% to 110% of the base size over its life
        const int size = std::max(2, int(c.size * grow));
        const float a = edge(c.age, c.life, 1.2f);
        if (a <= 0.01f) continue;
        painter.drawImage(*assets_.covers[size_t(c.image)], Rect{int(c.x) - size / 2, int(c.y) - size / 2, size, size},
                          uint8_t(255.0f * a), size / 24);
    }

    drawParticles(true);
}

std::vector<Step> defaultSteps() {
    return {
        {{0, 0, 0}, 5.0f, "background only"},
        {{0, 2, 1}, 5.0f, "2 covers, 1 glow"},
        {{100, 4, 1}, 5.0f, "4 covers, 100 particles, 1 glow"},
        {{300, 8, 2}, 5.0f, "8 covers, 300 particles, 2 glows"},
        {{1000, 12, 3}, 5.0f, "12 covers, 1000 particles, 3 glows"},
        // The light step again, after the heavy ones: a slower frame than in step 2 means the device has slowed down
        // (heat, or something else running). The device has no temperature sensor Linux can read.
        {{0, 2, 1}, 5.0f, "2 covers, 1 glow (again)"},
    };
}

}  // namespace bench
}  // namespace ui
