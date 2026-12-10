#include "ui-framework/bench/Bench.h"

#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>

namespace ui {
namespace bench {

namespace {

using Clock = std::chrono::steady_clock;

double epochNow() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

double ms(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

double cpuSeconds() {
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return double(u.ru_utime.tv_sec) + double(u.ru_stime.tv_sec) + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) * 1e-6;
}

double percentile(std::vector<double> &sorted, double p) {
    if (sorted.empty()) return 0;
    const double pos = p * double(sorted.size() - 1);
    const size_t lo = size_t(std::floor(pos)), hi = size_t(std::ceil(pos));
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (pos - double(lo));
}

// Frames of the last second, for the live numbers of the overlay.
class Window {
public:
    void add(double nowMs, double frameMs) {
        frames_.push_back({nowMs, frameMs});
        while (!frames_.empty() && nowMs - frames_.front().at > 1000.0) frames_.pop_front();
    }
    double meanMs() const {
        if (frames_.empty()) return 0;
        double s = 0;
        for (const auto &f : frames_) s += f.ms;
        return s / double(frames_.size());
    }
    double worstMs() const {
        double w = 0;
        for (const auto &f : frames_) w = std::max(w, f.ms);
        return w;
    }

private:
    struct F { double at, ms; };
    std::deque<F> frames_;
};

void drawOverlay(Painter &painter, const Window &win, int stepIndex, int stepCount, const Step &step) {
    const int k = std::max(1, painter.bounds().h / 1080);
    const int px = 26 * k, pad = 14 * k;
    const double mean = win.meanMs();
    char line1[96], line2[96];
    std::snprintf(line1, sizeof(line1), "%.1f fps   %.1f ms   worst %.1f ms", mean > 0 ? 1000.0 / mean : 0.0, mean, win.worstMs());
    std::snprintf(line2, sizeof(line2), "step %d/%d  %s", stepIndex + 1, stepCount, step.label);
    const int w = std::max(painter.measure(FontRole::Bold, px, line1), painter.measure(FontRole::Regular, px * 3 / 4, line2)) + 2 * pad;
    const int h = painter.lineHeight(FontRole::Bold, px) + painter.lineHeight(FontRole::Regular, px * 3 / 4) + 2 * pad;
    const Rect box{painter.bounds().w - w - 24 * k, 24 * k, w, h};
    painter.fillRoundedRect(box, 10 * k, Color{0, 0, 0, 190});
    painter.drawText(FontRole::Bold, px, box.x + pad, box.y + pad, line1, Color::rgb(0xFFFFFF));
    painter.drawText(FontRole::Regular, px * 3 / 4, box.x + pad, box.y + pad + painter.lineHeight(FontRole::Bold, px), line2, Color::rgb(0xB8C2D8));
}

}  // namespace

uint64_t hashCanvas(const Canvas &canvas) {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < canvas.height(); ++y) {
        const uint32_t *row = canvas.row(y);
        for (int x = 0; x < canvas.width(); ++x) {
            h ^= row[x];
            h *= 1099511628211ull;
        }
    }
    return h;
}

std::vector<StepResult> run(Canvas &canvas, Painter &painter, FancyScene &scene, const std::vector<Step> &steps,
                            const Options &options, const PresentFn &present, const StepDone &done) {
    std::vector<StepResult> results;
    if (steps.empty()) return results;
    Window window;
    const Clock::time_point origin = Clock::now();

    auto mustStop = [&]() {
        if (options.stopFlag && *options.stopFlag) return true;
        return options.maxWallSeconds > 0 && ms(origin, Clock::now()) / 1000.0 > options.maxWallSeconds;
    };

    // Warm-up: caches, the CPU's clock, lazily built tables. Not measured.
    scene.setLoad(steps.front().load);
    for (int i = 0; i < options.warmupFrames && !mustStop(); ++i) {
        scene.step();
        scene.draw(painter);
        if (present) present(canvas);
    }

    for (size_t si = 0; si < steps.size(); ++si) {
        const Step &step = steps[si];
        scene.setLoad(step.load);
        const int frames = std::max(1, int(std::lround(double(step.seconds) * 60.0 * double(options.secondsScale))));
        std::vector<double> totals;
        totals.reserve(size_t(frames));
        double sumScene = 0, sumRender = 0, sumOverlay = 0, sumPresent = 0;
        uint64_t hash = 0;

        const double wallStart = epochNow();
        const double cpu0 = cpuSeconds();
        const Clock::time_point wall0 = Clock::now();
        bool truncated = false;
        for (int f = 0; f < frames; ++f) {
            if (mustStop()) { truncated = true; break; }
            const Clock::time_point t0 = Clock::now();
            scene.step();
            const Clock::time_point t1 = Clock::now();
            scene.draw(painter);
            const Clock::time_point t2 = Clock::now();
            if (f == frames - 1) hash = hashCanvas(canvas);   // the scene without the overlay; not part of the timing below
            const Clock::time_point t2b = Clock::now();
            if (options.overlay) drawOverlay(painter, window, int(si), int(steps.size()), step);
            const Clock::time_point t3 = Clock::now();
            if (present) present(canvas);
            const Clock::time_point t4 = Clock::now();

            // The hash of the last frame is taken between t2 and t2b: leave it out of the frame's time.
            const double hashMs = (f == frames - 1) ? ms(t2, t2b) : 0.0;
            const double frame = ms(t0, t4) - hashMs;
            totals.push_back(frame);
            sumScene += ms(t0, t1);
            sumRender += ms(t1, t2);
            sumOverlay += ms(t2b, t3);
            sumPresent += ms(t3, t4);
            window.add(ms(origin, t4), frame);
        }
        const double wall = ms(wall0, Clock::now()) / 1000.0;
        const double cpu = cpuSeconds() - cpu0;

        if (totals.empty()) break;   // stopped before this step drew a frame
        const int done_frames = int(totals.size());
        StepResult r;
        r.truncated = truncated;
        r.wallStart = wallStart;
        r.wallEnd = epochNow();
        r.label = step.label;
        r.load = step.load;
        r.frames = done_frames;
        std::vector<double> sorted = totals;
        std::sort(sorted.begin(), sorted.end());
        double sum = 0;
        int missed = 0;
        for (double t : totals) {
            sum += t;
            if (t > 1000.0 / 60.0) ++missed;
        }
        r.meanMs = sum / done_frames;
        r.p50Ms = percentile(sorted, 0.50);
        r.p95Ms = percentile(sorted, 0.95);
        r.p99Ms = percentile(sorted, 0.99);
        r.worstMs = sorted.back();
        r.fps = r.meanMs > 0 ? 1000.0 / r.meanMs : 0;
        r.missedPct = 100.0 * missed / done_frames;
        r.sceneMs = sumScene / done_frames;
        r.renderMs = sumRender / done_frames;
        r.overlayMs = sumOverlay / done_frames;
        r.presentMs = sumPresent / done_frames;
        r.cpuBusy = wall > 0 ? cpu / wall : 0;
        r.hash = hash;
        results.push_back(r);
        if (done) done(int(si), r, canvas);
        if (truncated) break;
    }
    return results;
}

void printReport(const std::vector<StepResult> &results, const Options &options, int width, int height) {
    std::printf("\nrenderer: %s   %dx%d   unsynchronized, full redraw every frame\n", options.renderer.c_str(), width, height);
    std::printf("%-36s %6s %7s %7s %7s %7s %7s %6s %6s %6s  %s\n", "step", "frames", "mean", "p50", "p95", "p99", "worst", "fps", "miss%", "cpu", "scene hash");
    for (const StepResult &r : results) {
        std::printf("%-36s %6d %7.2f %7.2f %7.2f %7.2f %7.2f %6.1f %6.1f %6.2f  %s%016llx\n", r.label.c_str(), r.frames, r.meanMs, r.p50Ms,
                    r.p95Ms, r.p99Ms, r.worstMs, r.fps, r.missedPct, r.cpuBusy, r.truncated ? "(stopped) " : "", static_cast<unsigned long long>(r.hash));
    }
    std::printf("(times in ms per frame; cpu: 1.00 = one core fully busy; miss%%: frames over 16.7 ms)\n");
    std::printf("phases, mean ms per frame:\n%-36s %7s %7s %7s %7s\n", "step", "scene", "render", "overlay", "present");
    for (const StepResult &r : results)
        std::printf("%-36s %7.2f %7.2f %7.2f %7.2f\n", r.label.c_str(), r.sceneMs, r.renderMs, r.overlayMs, r.presentMs);
}

bool writeCsv(const std::string &path, const std::vector<StepResult> &results, const Options &options, int width, int height) {
    std::FILE *f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fprintf(f, "renderer,width,height,step,label,particles,covers,glows,frames,mean_ms,p50_ms,p95_ms,p99_ms,worst_ms,fps,"
                    "missed_60hz_pct,scene_ms,render_ms,overlay_ms,present_ms,cpu_busy,hash,wall_start,wall_end\n");
    int i = 0;
    for (const StepResult &r : results) {
        std::fprintf(f, "%s,%d,%d,%d,\"%s\",%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%016llx,%.2f,%.2f\n",
                     options.renderer.c_str(), width, height, ++i, r.label.c_str(), r.load.particles, r.load.covers, r.load.glows, r.frames,
                     r.meanMs, r.p50Ms, r.p95Ms, r.p99Ms, r.worstMs, r.fps, r.missedPct, r.sceneMs, r.renderMs, r.overlayMs, r.presentMs,
                     r.cpuBusy, static_cast<unsigned long long>(r.hash), r.wallStart, r.wallEnd);
    }
    return std::fclose(f) == 0;
}

}  // namespace bench
}  // namespace ui
